#define	__MODULE__	"VBKCMP"
#define	__IDENT__	"X.01-26ECO04"
#define	__REV__		"1.26.4"

/*
**++
**
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	vbkcmp.c
**
**  ABSTRACT:	/COMPARE and /VERIFY: the files of a saveset against the
**		files on the disk.
**
**  DESCRIPTION: The saveset is read in sequential mode.  Each file is
**		looked for under the directory of the command, or - under
**		/VERIFY, or /COMPARE without one - where it was saved from:
**		the base of its input specification, which the SUMMARY keeps.
**
**		Compared are the type, the contents of every DATA record
**		against the same octets on the disk, the size, and the target
**		of a symbolic link.  The holes of a sparse file are not read:
**		a region the saveset has no data for is not looked at.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  3-OCT-2026
**
**  MODIFICATION HISTORY:
**
**	X.01-26ECO04	29-NOV-2026	RRL
**		A DATAZ record the decoder had no memory for (VBK$DATA_GET STS$K_FATAL),
**		or with no memory for the buffer of the decompression, ends the
**		comparison with NOMEM, as for VBK$RD_NEXT; before, the file was
**		FILDAMAGED and counted a difference, or NOMEM was said and the
**		comparison went on.  /LOG: a file cut short for want of memory is not
**		said COMPARED (TheWorks todo of 29-NOV-2026).
**
**	X.01-26ECO03	29-NOV-2026	RRL
**		A saveset that does not open for want of memory says NOMEM (VBK$OPENMSG,
**		VBK$KEY_UNLOCK), not OPENIN or NOTSAVESET.  No memory to read its records
**		on (VBK$RD_NEXT STS$K_FATAL, a pipe's TRAILER among them) is NOMEM and
**		ends the comparison there, as no memory for the table of the FILE
**		records read does: the files not reached are not named missing
**		(COMPARERR, UNNAMED, CATCOUNT).  No memory for the buffer of the
**		comparison lets its context go (LeakSanitizer) (TheWorks todo of
**		29-NOV-2026).
**
**	X.01-26ECO02	29-NOV-2026	RRL
**		OPENIN and NOTSAVESET name a pipe as the other messages do:
**		"(standard input)", or node::file when a saveset of another node comes
**		through it (VBK$SPECNAME); CATCOUNT and UNNAMED too, through it
**		(TheWorks todos of 29-NOV-2026).
**
**	X.01-26ECO01	29-NOV-2026	RRL
**		The standard input is named "(standard input)" in CATCOUNT and
**		UNNAMED, not "-"
**		(TheWorks todo of 29-NOV-2026: small leftovers of 3c91f84).
**
**	X.01-26		29-NOV-2026	RRL
**		The entries of the catalog - at its place, or of a stream as they
**		come - are set against NENTRIES of the TRAILER: a catalog short of
**		them is a difference (CATCOUNT), not a saveset that agreed with the
**		disk (TheWorks todo of 29-NOV-2026).
**
**	X01-23		 7-OCT-2026	RRL
**		Compare in batch mode (VBK$RD_BATCH).
**
**	X01-22		 7-OCT-2026	RRL
**		The catalog set against the FILE records read: a file it has that the
**		stream did not give - lost in bad blocks, or never there - is a
**		difference (COMPARERR), so /VERIFY never says 0 over a missing file.
**
**	X01-07		 5-OCT-2026	RRL
**		CMPSUMM always; texts made by FAO.
**
**	X01-06		 5-OCT-2026	RRL
**		An encrypted saveset: VBK$KEY_UNLOCK before anything is read.
**
**	X01-04		 4-OCT-2026	RRL
**		DATAZ records are compared as DATA ones; a /PHYSICAL file
**		with its device.
**
**	X01-01		 3-OCT-2026	RRL
**		Initial version.
**
**--
*/

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<errno.h>
#include	<fcntl.h>
#include	<unistd.h>
#include	<sys/stat.h>
#include	<sys/ioctl.h>
#include	<linux/fs.h>

#include	"vbkdef.h"

#define	VBK$K_MAXBASE	VBACKUP$K_MAXSPEC

typedef struct vbk_cmp_t
{
	VBK$OPTS *	opts;
	VBK$RCTX	rctx;
	const char *	dir;			/* The directory of the command, NULL - the bases	*/
	char *		base [VBK$K_MAXBASE];
	unsigned	nbase;

	char		path [VBACKUP$K_SZ_PATH];
	char		name [VBACKUP$K_SZ_PATH];
	uint32_t	fileno;			/* The file being compared, 0 - none		*/
	int		fd;
	int		differs;		/* Reported already: one report a file		*/
	uint8_t *	buf;
	uint8_t *	zbuf;			/* A DATAZ record decompressed			*/

	uint64_t	nfiles, ndiff;
	uint8_t *	seen;			/* FILENOs of the FILE records read, a bit each	*/
	uint32_t	seensz;
	int		lossy;			/* Records were lost on the way			*/
	uint64_t	ncat;			/* The entries of the catalog met		*/
	int		nomem;			/* No memory to go on: the comparison stops	*/
} VBK$CMP;


/*
**  A FILE record read: its FILENO marked, whatever comes of it
*/
static	void	s_vbk$seen	(
		VBK$CMP *	a_cmp,
		uint32_t	a_fileno
			)
{
uint32_t	l_byte = a_fileno / 8;

	if ( l_byte >= a_cmp->seensz )
		{
		uint32_t	l_new = (l_byte + 1) * 2;
		uint8_t *	l_p;

		/* Not marked, it would be named missing: the comparison stops instead */
		if ( !(l_p = realloc(a_cmp->seen, l_new)) )
			{
			a_cmp->nomem	= 1;

			return;
			}

		memset(l_p + a_cmp->seensz, 0, l_new - a_cmp->seensz);
		a_cmp->seen	= l_p;
		a_cmp->seensz	= l_new;
		}

	a_cmp->seen [l_byte] |= (uint8_t) (1 << (a_fileno % 8));
}


static	void	s_vbk$differs	(
		VBK$CMP *	a_cmp,
	const	char *		a_what
			)
{
	if ( a_cmp->differs )
		return;

	a_cmp->differs	= 1;
	a_cmp->ndiff++;

	$VBKMSG(VBACKUP$_COMPARERR, a_cmp->path, a_what);
}


static	void	s_vbk$done	(
		VBK$CMP *	a_cmp
			)
{
	if ( !a_cmp->fileno )
		return;

	if ( a_cmp->fd >= 0 )
		close(a_cmp->fd);

	a_cmp->fd	= -1;
	a_cmp->fileno	= 0;
	a_cmp->nfiles++;

	/* Cut short for want of memory: not compared */
	if ( a_cmp->opts->log && !a_cmp->differs && !a_cmp->nomem )
		$VBKMSG(VBACKUP$_COMPARED, a_cmp->path);
}


/*
**  A FILE record of /PHYSICAL: the device, not a file named so
*/
static	int	s_vbk$isphys	(
	const	uint8_t *	a_body,
		uint32_t	a_len
			)
{
uint32_t	l_pos = 0, l_vlen;
uint16_t	l_tag;
const uint8_t *	l_val;

	while ( 1 & vbk$tlv_next(a_body, a_len, &l_pos, &l_tag, &l_vlen, &l_val) )
		if ( l_tag == VBK$K_TAG_PHYSICAL )
			return	1;

	return	0;
}


/*
**  A FILE record: find the file on the disk and compare what can be told
**  at once - the type, the target of a link
*/
static	void	s_vbk$file	(
		VBK$CMP *	a_cmp,
	const	uint8_t *	a_body,
		uint32_t	a_len
			)
{
VBK$OPTS *	l_o = a_cmp->opts;
VBK$ATTR	l_attr;
struct stat	l_st;
const char *	l_dir;
char		l_lnk [VBACKUP$K_SZ_PATH];
ssize_t		l_n;

	if ( !(1 & vbk$atr_parse(a_body, a_len, &l_attr)) )
		return;

	s_vbk$seen(a_cmp, l_attr.fileno);

	$VBKFAOB(a_cmp->name, sizeof(a_cmp->name), "!AD", l_attr.pathlen, l_attr.path);

	if ( l_o->nexclude && (1 & vbk$match(a_cmp->name, l_o->exclude, l_o->nexclude)) )
		return;

	if ( l_o->nselect && !(1 & vbk$match(a_cmp->name, l_o->select, l_o->nselect)) )
		return;

	l_dir	= a_cmp->dir ? a_cmp->dir : ((l_attr.baseidx < a_cmp->nbase) ? a_cmp->base [l_attr.baseidx] : ".");

	if ( !(1 & vbk$mkpath(l_dir, l_attr.path, l_attr.pathlen, a_cmp->path, sizeof(a_cmp->path))) )
		return;

	a_cmp->fileno	= l_attr.fileno;
	a_cmp->differs	= 0;
	a_cmp->fd	= -1;

	if ( lstat(a_cmp->path, &l_st) )
		{
		s_vbk$differs(a_cmp, "not found on the disk");
		return;
		}

	switch ( l_attr.ftype )
		{
		case	VBK$K_FT_REG:
		case	VBK$K_FT_HARDLINK:
			/* /PHYSICAL: the "file" is the device itself */
			if ( !S_ISREG(l_st.st_mode) && !(S_ISBLK(l_st.st_mode) && s_vbk$isphys(a_body, a_len)) )
				s_vbk$differs(a_cmp, "not a regular file on the disk");
			else if ( (l_attr.ftype == VBK$K_FT_REG) && (0 > (a_cmp->fd = open(a_cmp->path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC))) )
				$VBKMSG(VBACKUP$_OPENIN, a_cmp->path, errno, strerror(errno)), a_cmp->differs = 1, a_cmp->ndiff++;
			break;

		case	VBK$K_FT_DIR:
			if ( !S_ISDIR(l_st.st_mode) )
				s_vbk$differs(a_cmp, "not a directory on the disk");
			break;

		case	VBK$K_FT_SYMLINK:
			if ( !S_ISLNK(l_st.st_mode) )
				s_vbk$differs(a_cmp, "not a symbolic link on the disk");
			else if ( (0 > (l_n = readlink(a_cmp->path, l_lnk, sizeof(l_lnk)))) || ((uint32_t) l_n != l_attr.linklen)
				|| memcmp(l_lnk, l_attr.link, (size_t) l_n) )
				s_vbk$differs(a_cmp, "the link points elsewhere");
			break;

		case	VBK$K_FT_FIFO:
			if ( !S_ISFIFO(l_st.st_mode) )
				s_vbk$differs(a_cmp, "not a FIFO on the disk");
			break;

		case	VBK$K_FT_CHR:
		case	VBK$K_FT_BLK:
			if ( !S_ISCHR(l_st.st_mode) && !S_ISBLK(l_st.st_mode) )
				s_vbk$differs(a_cmp, "not a device on the disk");
			break;
		}
}


/*
**  A DATA or DATAZ record: the same octets are read from the disk.  No
**  memory to decompress it: NOMEM set, the comparison stops
*/
static	void	s_vbk$data	(
		VBK$CMP *	a_cmp,
		uint16_t	a_type,
	const	uint8_t *	a_body,
		uint32_t	a_len
			)
{
const uint8_t *	l_data;
uint32_t	l_n, l_fileno;
uint64_t	l_off;
ssize_t		l_rc;
char		l_what [96];
int		l_status;

	if ( !a_cmp->fileno || (a_cmp->fd < 0) || a_cmp->differs )
		return;

	/* No memory for the buffer: NOMEM is said at the end, by the caller */
	if ( (a_type == VBK$K_RT_DATAZ) && !a_cmp->zbuf && !(a_cmp->zbuf = malloc(VBK$K_MAXDATA)) )
		{
		a_cmp->nomem	= 1;
		return;
		}

	/* A record that does not decompress: the saveset is damaged there, the file cannot be told the same; no memory to decompress it - it says nothing of either */
	if ( STS$K_FATAL == (l_status = vbk$data_get(a_type, a_body, a_len, a_cmp->zbuf, &l_fileno, &l_off, &l_data, &l_n)) )
		{
		a_cmp->nomem	= 1;
		return;
		}

	if ( l_status != STS$K_SUCCESS )
		{
		$VBKMSG(VBACKUP$_FILDAMAGED, a_cmp->path);
		a_cmp->differs	= 1;
		a_cmp->ndiff++;
		return;
		}

	if ( l_fileno != a_cmp->fileno )
		return;

	if ( (l_rc = pread(a_cmp->fd, a_cmp->buf, l_n, (off_t) l_off)) != (ssize_t) l_n )
		{
		if ( l_rc < 0 )
			$VBKMSG(VBACKUP$_READERR, a_cmp->path, errno, strerror(errno)), a_cmp->differs = 1, a_cmp->ndiff++;
		else	s_vbk$differs(a_cmp, "the file on the disk is shorter");

		return;
		}

	if ( memcmp(a_cmp->buf, l_data, l_n) )
		{
		uint32_t	i = 0;

		while ( (i < l_n) && (a_cmp->buf [i] == l_data [i]) )
			i++;

		$VBKFAOB(l_what, sizeof(l_what), "the contents differ at octet !UQ", l_off + i);
		s_vbk$differs(a_cmp, l_what);
		}
}


/*
**  The FEND: the size
*/
static	void	s_vbk$fend	(
		VBK$CMP *	a_cmp,
	const	uint8_t *	a_body,
		uint32_t	a_len
			)
{
uint32_t	l_pos = 0, l_vlen;
uint64_t	l_size = 0;
uint16_t	l_tag;
const uint8_t *	l_val;
struct stat	l_st;

	if ( !a_cmp->fileno )
		return;

	while ( 1 & vbk$tlv_next(a_body, a_len, &l_pos, &l_tag, &l_vlen, &l_val) )
		if ( l_tag == VBK$K_TAG_SIZE )
			l_size	= vbk$tlv_getu(l_vlen, l_val);

	if ( (a_cmp->fd >= 0) && !fstat(a_cmp->fd, &l_st) )
		{
		uint64_t	l_now = (uint64_t) l_st.st_size;

		/* A device is as large as the kernel says, not as its inode */
		if ( S_ISBLK(l_st.st_mode) && ioctl(a_cmp->fd, BLKGETSIZE64, &l_now) )
			l_now	= l_size;

		if ( l_now != l_size )
			s_vbk$differs(a_cmp, "the size differs");
		}

	s_vbk$done(a_cmp);
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The /COMPARE operation, and the second pass of /VERIFY.
**
**  FORMAL PARAMETERS:
**
**	a_opts		The command
**	a_saveset	The saveset
**
**  RETURN VALUE:
**	STS$K_SUCCESS	- no difference;
**	STS$K_WARN	- differences, all reported;
**	STS$K_ERROR	- the saveset cannot be read.
**--
*/
/*
**  The entries of one CATALOG record: one the stream did not give is a
**  difference - its records lost, or never written
*/
static	void	s_vbk$catcmp	(
		VBK$CMP *	a_cmp,
	const	uint8_t *	a_body,
		uint32_t	a_len
			)
{
VBK$OPTS *	l_o = a_cmp->opts;
VBK$ATTR	l_attr;
const char *	l_dir;

	a_cmp->ncat += vbk$cat_count(a_body, a_len);

	for ( uint32_t l_off = 0; (l_off + 4) <= a_len; )
		{
		uint32_t	l_elen = vbk$get32(a_body + l_off);

		if ( (l_off + 4 + l_elen) > a_len )
			break;

		if ( (1 & vbk$atr_parse(a_body + l_off + 4, l_elen, &l_attr)) && (l_attr.status != VBK$K_FS_PRESENT)
			&& !(((l_attr.fileno / 8) < a_cmp->seensz) && (a_cmp->seen [l_attr.fileno / 8] & (1 << (l_attr.fileno % 8)))) )
			{
			$VBKFAOB(a_cmp->name, sizeof(a_cmp->name), "!AD", l_attr.pathlen, l_attr.path);
			l_dir	= a_cmp->dir ? a_cmp->dir : ((l_attr.baseidx < a_cmp->nbase) ? a_cmp->base [l_attr.baseidx] : ".");

			if ( !(l_o->nexclude && (1 & vbk$match(a_cmp->name, l_o->exclude, l_o->nexclude)))
				&& !(l_o->nselect && !(1 & vbk$match(a_cmp->name, l_o->select, l_o->nselect)))
				&& (1 & vbk$mkpath(l_dir, l_attr.path, l_attr.pathlen, a_cmp->path, sizeof(a_cmp->path))) )
				{
				a_cmp->ndiff++;
				$VBKMSG(VBACKUP$_COMPARERR, a_cmp->path, a_cmp->lossy ? "not compared: its records were lost in bad blocks"
							: "not compared: the catalog has it, the record stream does not");
				}
			}

		l_off	+= 4 + l_elen;
		}
}

/*
**  After the pass: the catalog - at its place, or for a stream as it came
*/
static	void	s_vbk$catpass	(
		VBK$CMP *	a_cmp,
	const	char *		a_spec
			)
{
VBK$LOC		l_loc = {0};
const uint8_t *	l_val, *l_body;
uint32_t	l_pos = 0, l_vlen, l_len;
uint16_t	l_tag, l_type;
uint64_t	l_nent;
int		l_hole, l_status;

	if ( !a_cmp->rctx.trailer || a_cmp->rctx.isstream )
		return;

	while ( 1 & vbk$tlv_next(a_cmp->rctx.trailer, a_cmp->rctx.trllen, &l_pos, &l_tag, &l_vlen, &l_val) )
		switch ( l_tag )
			{
			case	VBK$K_TAG_CATVOL:	l_loc.vol = (uint32_t) vbk$tlv_getu(l_vlen, l_val);	break;
			case	VBK$K_TAG_CATBLK:	l_loc.blk = vbk$tlv_getu(l_vlen, l_val);		break;
			case	VBK$K_TAG_CATOFF:	l_loc.off = (uint32_t) vbk$tlv_getu(l_vlen, l_val);	break;
			}

	if ( STS$K_ERROR == (l_hole = vbk$rd_seek(&a_cmp->rctx, &l_loc)) )
		{
		a_cmp->ndiff++;
		$VBKMSG(VBACKUP$_UNNAMED, VBK$SPECNAME(a_spec), "its catalog cannot be read");

		return;
		}

	l_hole	= (l_hole == STS$K_WARN);

	while ( (1 & (l_status = vbk$rd_next(&a_cmp->rctx, &l_type, &l_body, &l_len, NULL))) && (l_type != VBK$K_RT_END) )
		{
		l_hole	|= a_cmp->rctx.resync;

		if ( l_type == VBK$K_RT_CATALOG )
			s_vbk$catcmp(a_cmp, l_body, l_len);
		}

	/* No memory to read on: not a damaged catalog - NOMEM by the caller */
	if ( l_status == STS$K_FATAL )
		{
		a_cmp->nomem	= 1;

		return;
		}

	if ( l_hole )
		{
		a_cmp->ndiff++;
		$VBKMSG(VBACKUP$_UNNAMED, VBK$SPECNAME(a_spec), "its catalog is damaged");
		}
	else if ( !(1 & vbk$rd_catcount(&a_cmp->rctx, a_cmp->ncat, &l_nent)) )
		{
		a_cmp->ndiff++;
		$VBKMSG(VBACKUP$_CATCOUNT, VBK$SPECNAME(a_spec), a_cmp->ncat, l_nent);
		}
}


int	vbk$compare	(
		VBK$OPTS *	a_opts,
	const	char *		a_saveset
			)
{
VBK$CMP *	l_cmp;
const uint8_t *	l_body, *l_val;
uint32_t	l_len, l_pos = 0, l_vlen;
uint16_t	l_type, l_tag;
uint64_t	l_nent;
int		l_status, l_scat = 0, l_shole = 0, l_rdst = STS$K_SUCCESS;

	/* The context without its buffer goes too (LeakSanitizer) */
	if ( !(l_cmp = calloc(1, sizeof(*l_cmp))) || !(l_cmp->buf = malloc(VBK$K_MAXDATA)) )
		{
		free(l_cmp);

		return	$VBKMSG(VBACKUP$_NOMEM, ENOMEM, strerror(ENOMEM));
		}

	l_cmp->opts	= a_opts;
	l_cmp->fd	= -1;
	l_cmp->dir	= ((a_opts->op == VBACKUP$K_OP_COMPARE) && a_opts->output [0]) ? a_opts->output : NULL;

	if ( !(1 & (l_status = vbk$rd_open(&l_cmp->rctx, a_saveset, vbk$rdevent, (void *) a_saveset))) )
		{
		l_status = vbk$openmsg(l_status, a_saveset, l_cmp->rctx.err);
		free(l_cmp->buf);
		free(l_cmp);

		return	l_status;
		}

	/* Encrypted: the passphrase first - nothing of it can be read before */
	if ( !(1 & vbk$key_unlock(a_opts, &l_cmp->rctx, a_saveset)) )
		{
		vbk$rd_close(&l_cmp->rctx);
		free(l_cmp->buf);
		free(l_cmp);

		return	STS$K_ERROR;
		}


	/* Where the files came from, by the index their FILE records carry */
	while ( (1 & vbk$tlv_next(l_cmp->rctx.summary, l_cmp->rctx.sumlen, &l_pos, &l_tag, &l_vlen, &l_val)) && (l_cmp->nbase < VBK$K_MAXBASE) )
		if ( (l_tag == VBK$K_TAG_BASE) && (l_cmp->base [l_cmp->nbase] = strndup((const char *) l_val, l_vlen)) )
			l_cmp->nbase++;

	/* The records read ahead, decompressed on all the threads (X01-23) */
	vbk$rd_batch(&l_cmp->rctx);

	while ( 1 & (l_rdst = vbk$rd_next(&l_cmp->rctx, &l_type, &l_body, &l_len, NULL)) )
		{
		l_cmp->lossy |= l_cmp->rctx.resync;

		if ( l_cmp->rctx.resync && l_cmp->fileno )
			{
			$VBKMSG(VBACKUP$_FILDAMAGED, l_cmp->path);
			s_vbk$done(l_cmp);
			}

		if ( l_type == VBK$K_RT_FILE )
			{
			s_vbk$done(l_cmp);
			s_vbk$file(l_cmp, l_body, l_len);

			/* Its FILENO could not be kept: no memory to go on */
			if ( l_cmp->nomem )
				break;
			}
		else if ( (l_type == VBK$K_RT_DATA) || (l_type == VBK$K_RT_DATAZ) )
			{
			s_vbk$data(l_cmp, l_type, l_body, l_len);

			/* No memory to decompress it: no memory to go on */
			if ( l_cmp->nomem )
				break;
			}
		else if ( l_type == VBK$K_RT_FEND )
			s_vbk$fend(l_cmp, l_body, l_len);
		else if ( (l_type == VBK$K_RT_CATALOG) && l_cmp->rctx.isstream )
			{
			/* A stream: its catalog as it comes, all the FILE records before it */
			s_vbk$done(l_cmp);
			l_scat	= 1;
			l_shole	|= l_cmp->rctx.resync;
			s_vbk$catcmp(l_cmp, l_body, l_len);
			}
		else if ( (l_type == VBK$K_RT_CATALOG) || (l_type == VBK$K_RT_END) )
			break;
		}

	/* No memory to read on: the files of the catalog not reached are not missing - not named so; nor the one in hand compared */
	if ( l_rdst == STS$K_FATAL )
		l_cmp->nomem	= 1;

	s_vbk$done(l_cmp);
	l_cmp->lossy |= (l_cmp->rctx.nlost != 0);

	if ( !l_cmp->nomem )
		s_vbk$catpass(l_cmp, a_saveset);

	/* A stream knows its TRAILER - NENTRIES too - only at its end: read on past END to it */
	if ( !l_cmp->nomem && l_cmp->rctx.isstream && l_scat && !l_shole )
		{
		while ( !l_cmp->rctx.trailer && (1 & (l_rdst = vbk$rd_next(&l_cmp->rctx, &l_type, &l_body, &l_len, NULL))) )
			;

		if ( (l_rdst != STS$K_FATAL) && !(1 & vbk$rd_catcount(&l_cmp->rctx, l_cmp->ncat, &l_nent)) )
			{
			l_cmp->ndiff++;
			$VBKMSG(VBACKUP$_CATCOUNT, VBK$SPECNAME(a_saveset), l_cmp->ncat, l_nent);
			}
		}

	l_status = ((l_rdst == STS$K_FATAL) || l_cmp->nomem) ? $VBKMSG(VBACKUP$_NOMEM, ENOMEM, strerror(ENOMEM)) : l_cmp->ndiff ? STS$K_WARN : STS$K_SUCCESS;

	/* Always: a command says what it did, not only under /LOG */
	$VBKMSG(VBACKUP$_CMPSUMM, l_cmp->nfiles, l_cmp->ndiff);

	vbk$rd_close(&l_cmp->rctx);

	for ( unsigned i = 0; i < l_cmp->nbase; i++ )
		free(l_cmp->base [i]);

	free(l_cmp->buf);
	free(l_cmp->zbuf);
	free(l_cmp->seen);
	free(l_cmp);

	return	l_status;
}
