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
**		catcut <saveset> <new saveset>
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
**	X.01-26		29-NOV-2026	RRL
**		Initial version (TheWorks todo of 29-NOV-2026: no reader compared
**		NENTRIES with the catalog it read).
**
**--
*/

#define	__MODULE__	"CATCUT"
#define	__IDENT__	"X.01-26"
#define	__REV__		"1.26.0"

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>

#include	"vbkfmt.h"
#include	"vbkrd.h"
#include	"vbkwrt.h"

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

	if ( argc != 3 )
		{
		fprintf(stderr, "catcut: usage: catcut <saveset> <new saveset>\n");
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
			uint32_t	l_off = 0, l_last = 0;

			/* The last entry of the last CATALOG record: where it begins is where the record now ends */
			while ( (l_off + 4) <= l_catlen )
				{
				uint32_t	l_elen = vbk$get32(l_cat + l_off);

				if ( (l_off + 4 + l_elen) > l_catlen )
					break;

				l_last	= l_off;
				l_off	+= 4 + l_elen;
				}

			if ( !l_catlen || !(1 & vbk$wrt_record(&l_wctx, VBK$K_RT_CATALOG, l_cat, l_last, l_first ? &l_catloc : NULL)) )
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
