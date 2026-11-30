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
**		catcut [-far | -other | -name] <saveset> <new saveset>
**
**		With an option the entry is kept, and changed: -far - its
**		place moved past the end of the saveset; -other - its place
**		that of the entry before it (another FILE record, unless both
**		lie in one SOLID: give a saveset made /NOSOLID); -name - its
**		name one the record stream does not hold ("src/nowhere").  NENTRIES
**		agrees: that is a catalog whose entry cannot be followed to its
**		file (TheWorks todo of 29-NOV-2026: /EXTRACT said NOTFOUND).
**
**		The saveset is to be a plain one - not encrypted, not
**		compressed (the records of a SOLID come apart on the read),
**		one volume: written again by the same writer with the same
**		block and group size, the records before the catalog keep
**		their places, and so the places the catalog entries hold.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  29-NOV-2026
**
**  MODIFICATION HISTORY:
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
#define	__IDENT__	"X.01-26ECO01"
#define	__REV__		"1.26.1"

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>

#include	"vbkfmt.h"
#include	"vbkrd.h"
#include	"vbkwrt.h"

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
int		l_first = 1;
const char *	l_mode = NULL;

	if ( (argc == 4) && (argv [1][0] == '-') )
		{
		l_mode	= argv [1];
		argv++;
		argc--;
		}

	if ( (argc != 3) || (l_mode && strcmp(l_mode, "-far") && strcmp(l_mode, "-other") && strcmp(l_mode, "-name")) )
		{
		fprintf(stderr, "catcut: usage: catcut [-far | -other | -name] <saveset> <new saveset>\n");
		return	2;
		}

	if ( !(1 & vbk$rd_open(&l_rctx, argv [1], NULL, NULL)) || !l_rctx.trailer )
		{
		fprintf(stderr, "catcut: %s cannot be read, or has no TRAILER\n", argv [1]);
		return	2;
		}

	if ( !(1 & vbk$wrt_open(&l_wctx, argv [2], l_rctx.bsize, l_rctx.grpsz, 0, VBK$M_WRT_REPLACE | VBK$M_WRT_SYNC, l_rctx.summary, l_rctx.sumlen)) )
		{
		fprintf(stderr, "catcut: %s cannot be written, errno %d\n", argv [2], l_wctx.err);
		return	2;
		}

	while ( 1 & vbk$rd_next(&l_rctx, &l_type, &l_body, &l_len, NULL) )
		{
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

			if ( l_mode )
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

		if ( !(1 & vbk$wrt_record(&l_wctx, l_type, l_body, l_len, NULL)) )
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
	vbk$tlv_free(&l_trl);
	vbk$rd_close(&l_rctx);

	return	0;
}
