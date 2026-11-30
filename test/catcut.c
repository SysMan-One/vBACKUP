/*
**++
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	test/catcut.c
**
**  ABSTRACT:	For test/fault.sh: a saveset written again, record by
**		record, with the last entry of its catalog left out and its
**		TRAILER as it was - NENTRIES counting the entry no longer
**		there.  That is the saveset a save made when its catalog spool
**		lost the end of its entries (TheWorks todo of 29-NOV-2026); the
**		readers must say so (CATCOUNT), not take it for the whole.
**
**		catcut [-far | -other | -name | -chain] <saveset> <new saveset>
**
**		With an option the entry is kept, and changed: -far - its
**		place moved past the end of the saveset; -other - its place
**		that of the entry before it (another FILE record, unless both
**		lie in one SOLID: give a saveset made /NOSOLID); -name - its
**		name one the record stream does not hold ("src/nowhere"); -chain
**		- its place that of the first SOLID, the entry being in a later
**		one of the chain.  NENTRIES agrees: that is a catalog whose entry
**		cannot be followed to its file (TheWorks todos of 29-NOV-2026:
**		/EXTRACT said NOTFOUND; said nothing of a place in a SOLID chain).
**
**		The saveset is to be one volume, not encrypted: written again
**		by the same writer with the same block and group size.  A SOLID
**		is packed again (LZ4), the other records go out as they are, so the places
**		of the records may move: every place the catalog holds is moved
**		with its record.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  29-NOV-2026
**
**  MODIFICATION HISTORY:
**
**	X.01-26ECO02	29-NOV-2026	RRL
**		-chain; a SOLID packed again, and the places of the catalog moved
**		with their records (TheWorks todo of 29-NOV-2026: a wrong catalog
**		place inside a SOLID chain went unreported).
**
**	X.01-26ECO01	29-NOV-2026	RRL
**		-far, -other, -name: the last entry kept, its place or its name
**		changed (TheWorks todo of 29-NOV-2026: small leftovers of 3c91f84).
**
**	X.01-26		29-NOV-2026	RRL
**		Initial version (TheWorks todo of 29-NOV-2026: no reader compared
**		NENTRIES with the catalog it read).
**
**--
*/

#define	__MODULE__	"CATCUT"
#define	__IDENT__	"X.01-26ECO02"
#define	__REV__		"1.26.2"

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>

#include	"vbkfmt.h"
#include	"vbklz4.h"
#include	"vbkrd.h"
#include	"vbkwrt.h"

/*
**  The places of the records: where the saveset read had them, where the
**  new one has them
*/
typedef struct catcut_map_t
{
	VBK$LOC		old, new;
} CATCUT$MAP;

static	CATCUT$MAP *	s_map;
static	uint32_t	s_nmap, s_mapsz;

static	int	s_same	(const VBK$LOC *a_a, const VBK$LOC *a_b)
{
	return	(a_a->vol == a_b->vol) && (a_a->blk == a_b->blk) && (a_a->off == a_b->off);
}

static	int	s_mapput	(const VBK$LOC *a_old, const VBK$LOC *a_new)
{
	if ( s_nmap == s_mapsz )
		{
		CATCUT$MAP *	l_m = realloc(s_map, (s_mapsz ? 2 * s_mapsz : 1024) * sizeof(*l_m));

		if ( !l_m )
			return	0;

		s_map	= l_m;
		s_mapsz	= s_mapsz ? 2 * s_mapsz : 1024;
		}

	s_map [s_nmap].old = *a_old;
	s_map [s_nmap].new = *a_new;
	s_nmap++;

	return	1;
}

/*
**  The places of every entry of a CATALOG record body moved to where their
**  records now are; 0 - one of them has no record
*/
static	int	s_remap	(uint8_t *a_cat, uint32_t a_len)
{
	for ( uint32_t l_off = 0; (l_off + 4) <= a_len; )
		{
		uint32_t	l_elen = vbk$get32(a_cat + l_off), l_pos = 0, l_vlen;
		uint8_t *	l_ent = a_cat + l_off + 4, *l_lv = NULL, *l_lb = NULL, *l_lo = NULL;
		const uint8_t *	l_val;
		uint16_t	l_tag;
		VBK$LOC		l_loc = {0};

		if ( (l_off + 4 + l_elen) > a_len )
			break;

		while ( 1 & vbk$tlv_next(l_ent, l_elen, &l_pos, &l_tag, &l_vlen, &l_val) )
			{
			if ( (l_tag == VBK$K_TAG_LOCVOL) && (l_vlen == 4) )
				l_lv = (uint8_t *) l_val, l_loc.vol = vbk$get32(l_val);
			else if ( (l_tag == VBK$K_TAG_LOCBLK) && (l_vlen == 8) )
				l_lb = (uint8_t *) l_val, l_loc.blk = vbk$get64(l_val);
			else if ( (l_tag == VBK$K_TAG_LOCOFF) && (l_vlen == 4) )
				l_lo = (uint8_t *) l_val, l_loc.off = vbk$get32(l_val);
			}

		if ( l_lv && l_lb && l_lo )
			{
			uint32_t	i;

			for ( i = 0; (i < s_nmap) && !s_same(&s_map [i].old, &l_loc); i++ )
				;

			if ( i == s_nmap )
				return	0;

			vbk$put32(l_lv, s_map [i].new.vol);
			vbk$put64(l_lb, s_map [i].new.blk);
			vbk$put32(l_lo, s_map [i].new.off);
			}

		l_off	+= 4 + l_elen;
		}

	return	1;
}

/*
**  The SOLID gathered (its records, as they were in it) packed again and
**  written; its place mapped
*/
static	int	s_solflush	(VBK$WCTX *a_w, const uint8_t *a_sol, uint32_t a_len, const VBK$LOC *a_old, VBK$LOC *a_new)
{
uint8_t		l_hdr [VBK$K_SOLIDHDR], *l_z, *l_chk;
uint32_t	l_zlen = 0, l_codec = 0, l_n = 0;
int		l_ok;

	for ( uint32_t l_at = 0; (l_at + VBK$K_RECHDR) <= a_len; l_at += VBK$K_RECHDR + vbk$get32(a_sol + l_at + 4) )
		l_n += (vbk$get16(a_sol + l_at) == VBK$K_RT_FILE);

	if ( !(l_z = malloc(VBK$LZ4_BOUND(a_len))) || !(l_chk = malloc(a_len)) )
		return	free(l_z), 0;

	/* Not smaller packed: the test is to give a saveset whose SOLIDs pack */
	l_ok	= 1 & vbk$data_pack(1, a_sol, a_len, l_z, VBK$LZ4_BOUND(a_len), &l_zlen, &l_codec, l_chk);

	vbk$put32(l_hdr, l_codec);
	vbk$put32(l_hdr + 4, a_len);
	vbk$put32(l_hdr + 8, l_n);

	l_ok	= l_ok && (1 & vbk$wrt_rechdr(a_w, VBK$K_RT_SOLID, VBK$K_SOLIDHDR + l_zlen, a_new))
		&& (1 & vbk$wrt_bytes(a_w, l_hdr, sizeof(l_hdr))) && (1 & vbk$wrt_bytes(a_w, l_z, l_zlen)) && s_mapput(a_old, a_new);

	free(l_z);
	free(l_chk);

	return	l_ok;
}

/*
**  The entry <a_ent> (TLV items, <a_elen> octets) into <a_out>, changed as
**  <a_mode> says; <a_prev> - the entry before it, for -other
*/
static	int	s_change	(
	const	char *		a_mode,
	const	uint8_t *	a_ent,
		uint32_t	a_elen,
	const	uint8_t *	a_prev,
		uint32_t	a_plen,
		VBK$TLVB *	a_out
			)
{
const uint8_t *	l_val;
uint32_t	l_pos = 0, l_vlen, l_n = 0;
uint16_t	l_tag;

	while ( 1 & vbk$tlv_next(a_ent, a_elen, &l_pos, &l_tag, &l_vlen, &l_val) )
		{
		int	l_loc = (l_tag == VBK$K_TAG_LOCVOL) || (l_tag == VBK$K_TAG_LOCBLK) || (l_tag == VBK$K_TAG_LOCOFF);

		if ( !strcmp(a_mode, "-far") && (l_tag == VBK$K_TAG_LOCBLK) )
			l_n += vbk$tlv_u64(a_out, l_tag, vbk$tlv_getu(l_vlen, l_val) + 1000000) & 1;
		else if ( !strcmp(a_mode, "-name") && (l_tag == VBK$K_TAG_PATH) )
			l_n += vbk$tlv_put(a_out, l_tag, 11, "src/nowhere") & 1;
		else if ( !strcmp(a_mode, "-other") && l_loc )
			{
			const uint8_t *	l_pval;
			uint32_t	l_ppos = 0, l_pvlen;
			uint16_t	l_ptag;

			if ( !a_prev )
				return	0;

			while ( 1 & vbk$tlv_next(a_prev, a_plen, &l_ppos, &l_ptag, &l_pvlen, &l_pval) )
				if ( l_ptag == l_tag )
					l_n += vbk$tlv_put(a_out, l_tag, l_pvlen, l_pval) & 1;
			}
		else	vbk$tlv_put(a_out, l_tag, l_vlen, l_val);
		}

	/* Something written in place of what was there, or the option found nothing to change */
	return	l_n != 0;
}

int	main	(int argc, char **argv)
{
VBK$RCTX	l_rctx = {0};
VBK$WCTX	l_wctx = {0};
VBK$TLVB	l_trl = {0};
VBK$LOC		l_catloc = {0};
const uint8_t *	l_body, *l_val;
uint8_t *	l_cat = NULL;
uint32_t	l_len, l_catlen = 0, l_pos = 0, l_vlen, l_nvols;
uint64_t	l_nblocks;
uint16_t	l_type, l_tag;
int		l_first = 1, l_insol = 0, l_hasfirst = 0;
const char *	l_mode = NULL;
VBK$LOC		l_old, l_new, l_solold = {0}, l_firstsol = {0};

	if ( (argc == 4) && (argv [1][0] == '-') )
		{
		l_mode	= argv [1];
		argv++;
		argc--;
		}

	if ( (argc != 3) || (l_mode && strcmp(l_mode, "-far") && strcmp(l_mode, "-other") && strcmp(l_mode, "-name") && strcmp(l_mode, "-chain")) )
		{
		fprintf(stderr, "catcut: usage: catcut [-far | -other | -name | -chain] <saveset> <new saveset>\n");
		return	2;
		}

	if ( !(1 & vbk$rd_open(&l_rctx, argv [1], NULL, NULL)) || !l_rctx.trailer )
		{
		fprintf(stderr, "catcut: %s cannot be read, or has no TRAILER\n", argv [1]);
		return	2;
		}

	/* Of the same version: SOLID records are read only from a saveset of version 3 */
	l_wctx.solid	= (l_rctx.version == VBK$K_VERSION3);

	if ( !(1 & vbk$wrt_open(&l_wctx, argv [2], l_rctx.bsize, l_rctx.grpsz, 0, VBK$M_WRT_REPLACE | VBK$M_WRT_SYNC, l_rctx.summary, l_rctx.sumlen)) )
		{
		fprintf(stderr, "catcut: %s cannot be written, errno %d\n", argv [2], l_wctx.err);
		return	2;
		}

	while ( 1 & vbk$rd_next(&l_rctx, &l_type, &l_body, &l_len, &l_old) )
		{
		/* A record of a SOLID: the first of it brings the whole SOLID (SOL, SOLLEN), the others are in it */
		if ( l_rctx.insolid )
			{
			if ( l_insol && s_same(&l_old, &l_solold) )
				continue;

			l_solold = l_old;
			l_insol	= 1;

			if ( !s_solflush(&l_wctx, l_rctx.sol, l_rctx.sollen, &l_old, &l_new) )
				return	fprintf(stderr, "catcut: a SOLID cannot be packed or written again\n"), 2;

			if ( !l_hasfirst )
				l_firstsol = l_new, l_hasfirst = 1;

			continue;
			}

		l_insol	= 0;

		/* The CATALOG records are kept back one: the last of them goes out short of its last entry */
		if ( l_type == VBK$K_RT_CATALOG )
			{
			if ( l_cat && !(1 & vbk$wrt_record(&l_wctx, VBK$K_RT_CATALOG, l_cat, l_catlen, l_first ? &l_catloc : NULL)) )
				return	fprintf(stderr, "catcut: a CATALOG record cannot be written\n"), 2;

			if ( l_cat )
				l_first	= 0;

			free(l_cat);

			if ( !(l_cat = malloc(l_len ? l_len : 1)) )
				return	fprintf(stderr, "catcut: no memory\n"), 2;

			memcpy(l_cat, l_body, l_len);
			l_catlen = l_len;

			if ( !s_remap(l_cat, l_catlen) )
				return	fprintf(stderr, "catcut: a catalog entry gives a place no record had\n"), 2;

			continue;
			}

		if ( l_type == VBK$K_RT_END )
			{
			uint32_t	l_off = 0, l_last = 0, l_prev = 0, l_n = 0, l_newlen;
			uint8_t *	l_new;
			VBK$TLVB	l_ent = {0};

			/* The last entry of the last CATALOG record: where it begins is where the record now ends */
			while ( (l_off + 4) <= l_catlen )
				{
				uint32_t	l_elen = vbk$get32(l_cat + l_off);

				if ( (l_off + 4 + l_elen) > l_catlen )
					break;

				l_prev	= l_last;
				l_last	= l_off;
				l_off	+= 4 + l_elen;
				l_n++;
				}

			if ( !l_catlen )
				return	fprintf(stderr, "catcut: no CATALOG record\n"), 2;

			/* An option: the entry goes out changed, after those before it */
			l_newlen = l_last;

			/* -chain: the place of the first SOLID, the entry being in a later one */
			if ( l_mode && !strcmp(l_mode, "-chain") )
				{
				const uint8_t *	l_v;
				uint32_t	l_p = 0, l_vl, l_n = 0;
				uint16_t	l_t;
				VBK$LOC		l_here = {0};

				while ( 1 & vbk$tlv_next(l_cat + l_last + 4, vbk$get32(l_cat + l_last), &l_p, &l_t, &l_vl, &l_v) )
					{
					if ( (l_t == VBK$K_TAG_LOCVOL) && (l_vl == 4) )
						l_here.vol = vbk$get32(l_v), l_n++;
					else if ( (l_t == VBK$K_TAG_LOCBLK) && (l_vl == 8) )
						l_here.blk = vbk$get64(l_v), l_n++;
					else if ( (l_t == VBK$K_TAG_LOCOFF) && (l_vl == 4) )
						l_here.off = vbk$get32(l_v), l_n++;
					else if ( (l_t == VBK$K_TAG_SOLID) && (l_vl == 1) && l_v [0] )
						l_n += 10;
					}

				if ( !l_hasfirst || (l_n != 13) || s_same(&l_here, &l_firstsol) )
					return	fprintf(stderr, "catcut: the last entry is not in a SOLID after the first one\n"), 2;

				for ( l_p = 0; 1 & vbk$tlv_next(l_cat + l_last + 4, vbk$get32(l_cat + l_last), &l_p, &l_t, &l_vl, &l_v); )
					{
					if ( l_t == VBK$K_TAG_LOCVOL )
						vbk$put32((uint8_t *) l_v, l_firstsol.vol);
					else if ( l_t == VBK$K_TAG_LOCBLK )
						vbk$put64((uint8_t *) l_v, l_firstsol.blk);
					else if ( l_t == VBK$K_TAG_LOCOFF )
						vbk$put32((uint8_t *) l_v, l_firstsol.off);
					}

				l_newlen = l_catlen;
				}
			else if ( l_mode )
				{
				if ( !s_change(l_mode, l_cat + l_last + 4, vbk$get32(l_cat + l_last), (l_n > 1) ? l_cat + l_prev + 4 : NULL,
						(l_n > 1) ? vbk$get32(l_cat + l_prev) : 0, &l_ent) )
					return	fprintf(stderr, "catcut: the last entry cannot be changed by %s\n", l_mode), 2;

				if ( !(l_new = realloc(l_cat, (size_t) l_last + 4 + l_ent.len)) )
					return	fprintf(stderr, "catcut: no memory\n"), 2;

				l_cat	= l_new;
				vbk$put32(l_cat + l_last, l_ent.len);
				memcpy(l_cat + l_last + 4, l_ent.buf, l_ent.len);
				l_newlen = l_last + 4 + l_ent.len;
				vbk$tlv_free(&l_ent);
				}

			if ( !(1 & vbk$wrt_record(&l_wctx, VBK$K_RT_CATALOG, l_cat, l_newlen, l_first ? &l_catloc : NULL)) )
				return	fprintf(stderr, "catcut: the last CATALOG record cannot be written\n"), 2;
			}

		if ( !(1 & vbk$wrt_record(&l_wctx, l_type, l_body, l_len, &l_new)) || !s_mapput(&l_old, &l_new) )
			return	fprintf(stderr, "catcut: a record of type %u cannot be written\n", l_type), 2;
		}

	vbk$wrt_finish(&l_wctx, &l_nblocks, &l_nvols);

	/* The TRAILER as it was, but for the place of the catalog and the blocks */
	while ( 1 & vbk$tlv_next(l_rctx.trailer, l_rctx.trllen, &l_pos, &l_tag, &l_vlen, &l_val) )
		switch ( l_tag )
			{
			case	VBK$K_TAG_CATVOL:	vbk$tlv_u32(&l_trl, l_tag, l_catloc.vol);	break;
			case	VBK$K_TAG_CATBLK:	vbk$tlv_u64(&l_trl, l_tag, l_catloc.blk);	break;
			case	VBK$K_TAG_CATOFF:	vbk$tlv_u32(&l_trl, l_tag, l_catloc.off);	break;
			case	VBK$K_TAG_NBLOCKS:	vbk$tlv_u64(&l_trl, l_tag, l_nblocks);	break;
			case	VBK$K_TAG_NVOLS:	vbk$tlv_u32(&l_trl, l_tag, l_nvols);		break;
			default:			vbk$tlv_put(&l_trl, l_tag, l_vlen, l_val);	break;
			}

	if ( !(1 & vbk$wrt_close(&l_wctx, l_trl.buf, l_trl.len)) )
		return	fprintf(stderr, "catcut: %s cannot be closed\n", argv [2]), 2;

	free(l_cat);
	free(s_map);
	vbk$tlv_free(&l_trl);
	vbk$rd_close(&l_rctx);

	return	0;
}
