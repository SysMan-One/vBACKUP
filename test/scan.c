#define	__MODULE__	"SCAN"
#define	__IDENT__	"X.01-26ECO01"
#define	__REV__		"1.26.1"

/*
**++
**
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	scan.c
**
**  ABSTRACT:	The differential test of lib/vbkscn.c: every text the utility
**		parsed by strtoull(), strtoul(), strtol() and sscanf() up to
**		X01-25, parsed by the old code (copied here as it was) and by
**		$SCAN_FAO of StarLet 1.9.1 (VBK$SCN_*, called as the callers call
**		them).
**
**		The CLI$K_NUM qualifiers (/BLOCK_SIZE, /GROUP_SIZE, /PARITY,
**		/LEVEL) are not here: they stay with strtoull(.., 0), the language
**		of the CLI that has checked them.
**
**  DESCRIPTION: Usage:  scan [mountinfo-file]
**
**		(a) The texts a legitimate producer writes - the values the manual
**		shows, the lines the kernel writes (the samples below, and every
**		line of /proc/self/mountinfo and /proc/swaps of this machine) - must
**		give IDENTICAL results by both.
**		(b) The hostile texts must be refused by the new code; where the
**		old code took one, the line "INTENDED" says what it made of it.
**		Exit status 0 - all checks passed.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  29-NOV-2026
**
**  MODIFICATION HISTORY:
**
**	X.01-26ECO01	29-NOV-2026	RRL
**		The overlong mountinfo lines: their formats in an array, not behind a
**		pointer GCC took for one that may be NULL, and the result of
**		snprintf checked - the build with -fsanitize and -Werror stopped on
**		-Wformat-truncation (TheWorks todo of 29-NOV-2026).
**
**	X.01-26		29-NOV-2026	RRL
**		Initial version.
**
**--
*/

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<strings.h>
#include	<errno.h>
#include	<stdint.h>
#include	<inttypes.h>
#include	<limits.h>

#include	"utility_routines.h"
#include	"starlet.h"
#include	"vbkscn.h"

static	int	s_nchk, s_fail, s_nintended;

#define	$CHECK(cond, ...)	do { s_nchk++; if ( !(cond) ) { s_fail++; printf("  FAIL %s:%d: ", __FILE__, __LINE__);	\
				printf(__VA_ARGS__); printf("\n"); } } while (0)

/* A printable copy of a text for the report: control bytes as \xHH, cut at 60 */
static	const char *	s_show	(const char *a_s, size_t a_len)
{
static	char	l_buf [8][256];
static	int	l_i;
char	*l_o = l_buf [l_i = (l_i + 1) % 8];
size_t	l_n = 0;

	for ( size_t i = 0; (i < a_len) && (l_n < 200); i++ )
		{
		unsigned char	c = (unsigned char) a_s [i];

		if ( i == 60 )
			{
			l_n += (size_t) sprintf(l_o + l_n, "...(%zu bytes)", a_len);
			break;
			}

		if ( (c < 0x20) || (c >= 0x7f) || (c == '"') )
			l_n += (size_t) sprintf(l_o + l_n, "\\x%02X", c);
		else	l_o [l_n++] = (char) c;
		}

	l_o [l_n] = '\0';

	return	l_o;
}


/*
**  ===== The old code, as it was in X01-25 =====
*/

/* src/vbackup.c X01-25, s_vbk$cvtsize() of /VOLUME_SIZE, verbatim */
static	int	s_vbk$cvtsize	(
	const	char *		a_str,
		uint64_t *	a_size
			)
{
char *		l_end;
uint64_t	l_v;

	errno	= 0;
	l_v	= strtoull(a_str, &l_end, 10);

	if ( errno || (l_end == a_str) )
		return	STS$K_ERROR;

	switch ( *l_end )
		{
		case	'k':	case	'K':	l_v <<= 10;	l_end++;	break;
		case	'm':	case	'M':	l_v <<= 20;	l_end++;	break;
		case	'g':	case	'G':	l_v <<= 30;	l_end++;	break;
		case	't':	case	'T':	l_v <<= 40;	l_end++;	break;
		}

	if ( *l_end && strcasecmp(l_end, "B") )
		return	STS$K_ERROR;

	*a_size	= l_v;

	return	STS$K_SUCCESS;
}

/* src/vbackup.c X01-25, /BY_OWNER when getpwnam() finds no such user */
static	int	s_old_byowner	(const char *l_str, uint32_t *a_uid)
{
char	*l_end;
uint32_t	l_uid;

	l_uid	= (uint32_t) strtoul(l_str, &l_end, 10);	/* (uid_t) */

	if ( *l_end || (l_end == l_str) )
		return	STS$K_ERROR;

	*a_uid	= l_uid;

	return	STS$K_SUCCESS;
}

/* src/vbkpre.c, src/vbkzpl.c, lib/vbkpar.c X01-25: "if ( l_env && *l_env ) l_n = strtol(l_env, NULL, 10);" */
static	long	s_old_envthr	(const char *l_env, long a_def)
{
long	l_n = a_def;

	if ( l_env && *l_env )
		l_n	= strtol(l_env, NULL, 10);

	return	l_n;
}

/* src/vbkkey.c X01-25, vbk$key_iter(), the variable passed in; VBK$K_KDFMIN 1000, VBK$K_KDFITER 600000 */
#define	OLD$K_KDFMIN	1000
#define	OLD$K_KDFITER	600000

static	uint32_t	s_old_kdfiter	(const char *l_env)
{
unsigned long	l_n;

	if ( l_env && *l_env && ((l_n = strtoul(l_env, NULL, 10)) >= OLD$K_KDFMIN) && (l_n <= 0xFFFFFFFFUL) )
		return	(uint32_t) l_n;

	return	OLD$K_KDFITER;
}

/* src/vbkimg.c X01-25, s_vbk$findmnt(): the two sscanf() of a line */
typedef struct old_mnt_t
{
	unsigned	ma, mi;
	char		root [4096];
	char		point [4096];
	char		opts [1024];
	char		fstype [64];
	char		source [4096];
} OLD$MNT;

static	int	s_old_mntfull	(const char *l_line, OLD$MNT *l_m)
{
const char	*l_dash;

	if ( 5 != sscanf(l_line, "%*s %*s %u:%u %4095s %4095s %1023s", &l_m->ma, &l_m->mi, l_m->root, l_m->point, l_m->opts) )
		return	0;

	/* After the optional fields, " - ": the type and the source */
	if ( !(l_dash = strstr(l_line, " - ")) || (2 != sscanf(l_dash + 3, "%63s %4095s", l_m->fstype, l_m->source)) )
		return	0;

	return	1;
}

/* src/vbkphy.c X01-25, s_vbk$mounted(): the sscanf() of a line */
static	int	s_old_mnthead	(const char *l_line, OLD$MNT *l_m)
{
	return	4 == sscanf(l_line, "%*s %*s %u:%u %*s %4095s %1023s", &l_m->ma, &l_m->mi, l_m->point, l_m->opts);
}

/* src/vbkphy.c X01-25, s_vbk$mounted(): what one line said of a device - 0 not it, 1 read-only, 2 read-write */
static	int	s_old_mntstate	(const char *l_line, unsigned a_ma, unsigned a_mi)
{
OLD$MNT	l_m;

	if ( !s_old_mnthead(l_line, &l_m) )
		return	0;

	if ( (l_m.ma != a_ma) || (l_m.mi != a_mi) )
		return	0;

	return	(!strncmp(l_m.opts, "rw", 2) && ((l_m.opts [2] == ',') || !l_m.opts [2])) ? 2 : 1;
}

/* src/vbkphy.c X01-25, s_vbk$held(): a line of /proc/swaps, the file name taken when it begins with '/' */
static	int	s_old_swap	(const char *l_line, char *l_spec)
{
	return	(1 == sscanf(l_line, "%4095s", l_spec)) && (l_spec [0] == '/');
}


/*
**  ===== The new code, called as its callers call it =====
*/
static	int	s_new_size	(const char *a_str, uint64_t *a_v, size_t *a_pos)
{
	return	vbk$scn_size(a_str, strlen(a_str), a_v, a_pos);
}

static	int	s_new_byowner	(const char *a_str, uint32_t *a_uid, size_t *a_pos)
{
uint64_t	l_v;
int		l_sts;

	if ( 1 & (l_sts = vbk$scn_dec(a_str, strlen(a_str), UINT32_MAX, &l_v, a_pos)) )
		*a_uid	= (uint32_t) l_v;

	return	l_sts;
}

/* vbkpre.c, vbkzpl.c, vbkpar.c: the variable, or the default */
static	long	s_new_envthr	(const char *a_env, long a_def, int *a_sts)
{
long	l_n = a_def;
int64_t	l_v;

	if ( 1 & (*a_sts = vbk$scn_env("TEST_THREADS", a_env, INT32_MIN, INT32_MAX, &l_v)) )
		l_n	= (long) l_v;

	return	l_n;
}

static	uint32_t	s_new_kdfiter	(const char *a_env, int *a_sts)
{
int64_t	l_n;

	if ( (1 & (*a_sts = vbk$scn_env("TEST_KDFITER", a_env, 0, UINT32_MAX, &l_n))) && (l_n >= OLD$K_KDFMIN) )
		return	(uint32_t) l_n;

	return	OLD$K_KDFITER;
}


/*
**  ===== The corpora and the comparisons =====
*/

static	const char *	s_size_legit [] = {
	"0", "1", "100K", "100k", "4G", "4g", "4GB", "4gb", "4Gb", "4gB", "1M", "1MB", "2T", "2TB", "1048576", "1048576B",
	"1048576b", "851968", "007", "16777215T", "17179869183G", "18446744073709551615", "18446744073709551615B"
	};

static	const char *	s_size_hostile [] = {
	"", "-1", "+4G", " 4G", "4G ", "4X", "4GBB", "4 G", "K", "B", "16777216T", "17179869184G", "18446744073709551616",
	"0x10", "4GiB", "4KM", "4\r", "4G\n", "-4G", "4.5G", "4,5G"
	};

static	void	s_test_size	(void)
{
uint64_t	l_old, l_new;
size_t		l_pos;
int		l_osts, l_sts;

	printf("sizes (/VOLUME_SIZE)\n");

	for ( unsigned i = 0; i < sizeof(s_size_legit) / sizeof(s_size_legit [0]); i++ )
		{
		l_old	= l_new = 777;
		l_osts	= s_vbk$cvtsize(s_size_legit [i], &l_old);
		l_sts	= s_new_size(s_size_legit [i], &l_new, &l_pos);
		$CHECK((1 & l_osts) && (1 & l_sts) && (l_new == l_old), "size \"%s\": old sts %d %" PRIu64 ", new sts %#x %" PRIu64,
			s_size_legit [i], l_osts, l_old, l_sts, l_new);
		}

	for ( unsigned i = 0; i < sizeof(s_size_hostile) / sizeof(s_size_hostile [0]); i++ )
		{
		l_old	= l_new = 777;
		l_osts	= s_vbk$cvtsize(s_size_hostile [i], &l_old);
		l_sts	= s_new_size(s_size_hostile [i], &l_new, &l_pos);
		$CHECK(!(1 & l_sts) && (l_new == 777) && (l_pos <= strlen(s_size_hostile [i])),
			"size \"%s\" not refused cleanly: sts %#x pos %zu", s_show(s_size_hostile [i], strlen(s_size_hostile [i])), l_sts, l_pos);

		if ( 1 & l_osts )
			{
			printf("  INTENDED size \"%s\": old took %" PRIu64 ", new refuses at column %zu (%s)\n",
				s_show(s_size_hostile [i], strlen(s_size_hostile [i])), l_old, l_pos + 1, vbk$scn_why(l_sts));
			s_nintended++;
			}
		}
}

static	const char *	s_uid_legit [] = { "0", "1", "1000", "65534", "65535", "4294967294", "4294967295", "007", "00" };
static	const char *	s_uid_hostile [] = {
	"", "-1", "+5", " 5", "5 ", "5x", "4294967296", "99999999999999999999", "0x10", "-0", "1000\n"
	};

static	void	s_test_uid	(void)
{
uint32_t	l_old, l_new;
size_t		l_pos;
int		l_osts, l_sts;

	printf("user IDs (/BY_OWNER)\n");

	for ( unsigned i = 0; i < sizeof(s_uid_legit) / sizeof(s_uid_legit [0]); i++ )
		{
		l_old	= l_new = 4242;
		l_osts	= s_old_byowner(s_uid_legit [i], &l_old);
		l_sts	= s_new_byowner(s_uid_legit [i], &l_new, &l_pos);
		$CHECK((1 & l_osts) && (1 & l_sts) && (l_new == l_old), "uid \"%s\": old %d %u, new %#x %u", s_uid_legit [i], l_osts, l_old,
			l_sts, l_new);
		}

	for ( unsigned i = 0; i < sizeof(s_uid_hostile) / sizeof(s_uid_hostile [0]); i++ )
		{
		l_old	= l_new = 4242;
		l_osts	= s_old_byowner(s_uid_hostile [i], &l_old);
		l_sts	= s_new_byowner(s_uid_hostile [i], &l_new, &l_pos);
		$CHECK(!(1 & l_sts) && (l_new == 4242), "uid \"%s\" not refused cleanly: sts %#x", s_show(s_uid_hostile [i],
			strlen(s_uid_hostile [i])), l_sts);

		if ( 1 & l_osts )
			{
			printf("  INTENDED uid \"%s\": old took %u, new refuses at column %zu (%s)\n",
				s_show(s_uid_hostile [i], strlen(s_uid_hostile [i])), l_old, l_pos + 1, vbk$scn_why(l_sts));
			s_nintended++;
			}
		}
}

static	const char *	s_thr_legit [] = { "0", "1", "2", "8", "64", "65", "100", "-1", "-5", "007", "2147483647", "-2147483648" };
static	const char *	s_thr_hostile [] = { "abc", "4x", " 4", "+4", "4 ", "4\n", "0x4", "2147483648", "99999999999", "-", "--1", "1e2", "4.0" };

static	void	s_test_env	(void)
{
long		l_old, l_new;
uint32_t	l_okdf, l_nkdf;
int		l_sts;
static	const char *	l_kdf_legit [] = { "1000", "1001", "600000", "4294967295", "999", "0", "1", "000001000" };
static	const char *	l_kdf_hostile [] = { "-5", "4294967296", "abc", "1000x", " 1000", "+1000", "18446744073709551615" };

	printf("environment (VBACKUP_PREFETCH, VBACKUP_ZTHREADS, VBACKUP_CTHREADS, VBACKUP_KDFITER) - the warnings of the new code go to stderr\n");

	/* Unset and empty: no value, the default, both */
	l_old	= s_old_envthr(NULL, 33);
	l_new	= s_new_envthr(NULL, 33, &l_sts);
	$CHECK((l_old == 33) && (l_new == 33) && (l_sts == STS$K_WARN), "env NULL: old %ld new %ld sts %#x", l_old, l_new, l_sts);
	l_old	= s_old_envthr("", 33);
	l_new	= s_new_envthr("", 33, &l_sts);
	$CHECK((l_old == 33) && (l_new == 33) && (l_sts == STS$K_WARN), "env \"\": old %ld new %ld sts %#x", l_old, l_new, l_sts);

	for ( unsigned i = 0; i < sizeof(s_thr_legit) / sizeof(s_thr_legit [0]); i++ )
		{
		l_old	= s_old_envthr(s_thr_legit [i], 33);
		l_new	= s_new_envthr(s_thr_legit [i], 33, &l_sts);
		$CHECK((1 & l_sts) && (l_new == l_old), "threads \"%s\": old %ld, new %#x %ld", s_thr_legit [i], l_old, l_sts, l_new);
		}

	for ( unsigned i = 0; i < sizeof(s_thr_hostile) / sizeof(s_thr_hostile [0]); i++ )
		{
		l_old	= s_old_envthr(s_thr_hostile [i], 33);
		l_new	= s_new_envthr(s_thr_hostile [i], 33, &l_sts);
		$CHECK(!(1 & l_sts) && (l_new == 33), "threads \"%s\" not refused: sts %#x value %ld", s_show(s_thr_hostile [i],
			strlen(s_thr_hostile [i])), l_sts, l_new);
		printf("  INTENDED threads \"%s\": old took %ld, new keeps the default (%s)\n", s_show(s_thr_hostile [i],
			strlen(s_thr_hostile [i])), l_old, vbk$scn_why(l_sts));
		s_nintended++;
		}

	for ( unsigned i = 0; i < sizeof(l_kdf_legit) / sizeof(l_kdf_legit [0]); i++ )
		{
		l_okdf	= s_old_kdfiter(l_kdf_legit [i]);
		l_nkdf	= s_new_kdfiter(l_kdf_legit [i], &l_sts);
		$CHECK((1 & l_sts) && (l_nkdf == l_okdf), "kdfiter \"%s\": old %u, new %#x %u", l_kdf_legit [i], l_okdf, l_sts, l_nkdf);
		}

	for ( unsigned i = 0; i < sizeof(l_kdf_hostile) / sizeof(l_kdf_hostile [0]); i++ )
		{
		l_okdf	= s_old_kdfiter(l_kdf_hostile [i]);
		l_nkdf	= s_new_kdfiter(l_kdf_hostile [i], &l_sts);
		$CHECK(!(1 & l_sts) && (l_nkdf == OLD$K_KDFITER), "kdfiter \"%s\" not refused: sts %#x value %u", l_kdf_hostile [i], l_sts, l_nkdf);

		if ( l_okdf != OLD$K_KDFITER )
			{
			printf("  INTENDED kdfiter \"%s\": old took %u, new keeps the default %u (%s)\n", l_kdf_hostile [i], l_okdf, l_nkdf,
				vbk$scn_why(l_sts));
			s_nintended++;
			}
		}
}


/*
**  mountinfo: the kernel's lines (proc(5), the forms of show_mountinfo()) and this machine's
*/
static	const char *	s_mnt_legit [] = {
	"36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 - ext3 /dev/root rw,errors=continue\n",
	"36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 - ext3 /dev/root rw,errors=continue",
	"29 1 254:1 / / rw,relatime - ext4 /dev/vda1 rw,errors=remount-ro\n",
	"26 29 0:6 / /dev rw,nosuid,relatime - devtmpfs udev rw,size=4049008k,nr_inodes=1012252,mode=755,inode64\n",
	"34 29 0:29 / /home/agent/WorkBench rw,relatime - 9p WorkBench rw,cache=0x5,access=client,msize=512000,trans=virtio\n",
	"100 29 8:1 / /boot rw,relatime shared:5 master:3 propagation_from:2 unbindable - vfat /dev/sda1 rw,fmask=0022\n",
	"101 29 8:2 /sub\\040dir /mnt/with\\040space\\011tab ro,relatime shared:7 - ext4 /dev/disk\\040x ro\n",
	"102 29 4095:1048575 / /m rw - xfs /dev/mapper/vg-lv rw,attr2,inode64\n",
	"2147483647 2147483647 0:0 / /x rw - tmpfs tmpfs rw\n",
	"103 29 0:45 / /run/a rw,nosuid - fuse.sshfs user@host:/path rw,user_id=0\n",
	"104 29 0:46 / /tmp/e rw - tmpfs  rw,size=1k\n",			/* A mount of "": the source empty	*/
	"105 29 0:47 / /crlf rw - ext4 /dev/sdb1 rw\r\n",
	"106 29 0:48 / /nooptsuper rw - ext4 /dev/sdb2\n",			/* No super options: the source ends at LF */
	"107 29 0:49 /\\134back /pt rw - ext4 /dev/sdc1 rw\n",
	"0108 029 008:001 / /lz rw - ext4 /dev/sdd1 rw\n"			/* Leading zeros: %u and !UL read them alike */
	};

/* Each with whether the head (VBK$K_MNT_HEAD, vbkphy.c) is wrong too: the head does not look past the options */
static	const struct	{ const char *line; int headbad; } s_mnt_hostile [] = {
	{ "",										1 },
	{ "\n",									1 },
	{ "36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 ext3 /dev/root rw\n",		0 },	/* No " - "			*/
	{ "36 35 98:0 /mnt1 /mnt2\n",							1 },	/* Cut short			*/
	{ "36 35 98:0 /mnt1\n",							1 },
	{ "36 35 0x62:0 / /m rw - ext4 /dev/x rw\n",					1 },
	{ "36 35 -1:0 / /m rw - ext4 /dev/x rw\n",					1 },
	{ "36 35 4294967296:0 / /m rw - ext4 /dev/x rw\n",				1 },
	{ "36 35 98:+0 / /m rw - ext4 /dev/x rw\n",					1 },
	{ "36  35 98:0 / /m rw - ext4 /dev/x rw\n",					1 },	/* Two blanks			*/
	{ " 36 35 98:0 / /m rw - ext4 /dev/x rw\n",					1 },	/* A leading blank		*/
	{ "36\t35\t98:0\t/\t/m\trw - ext4 /dev/x rw\n",				1 },	/* Tabs				*/
	{ "x 35 98:0 / /m rw - ext4 /dev/x rw\n",					1 },	/* A mount ID not a number	*/
	{ "-36 35 98:0 / /m rw - ext4 /dev/x rw\n",					1 },	/* A negative mount ID		*/
	{ "36 35 98 / /m rw - ext4 /dev/x rw\n",					1 },	/* No minor			*/
	{ "36 35 98:0 / /m rw - \n",							0 },	/* No type			*/
	{ "36 35 98:0 / /m rw - ext4\n",						0 },	/* No source			*/
	{ "36 35 98:0 / /m rw -ext4 /dev/x rw\n",					0 },
	{ "36 35 98:0 / /m rw - ext4 /dev/x\trw\n",					0 },	/* A tab after the source: !. takes it, the old %s too - see below */
	};

static	int	s_mnt_same_full	(const OLD$MNT *a_o, const VBK$MNTLINE *a_n)
{
	return	(a_o->ma == a_n->major) && (a_o->mi == a_n->minor) && !strcmp(a_o->root, a_n->root) && !strcmp(a_o->point, a_n->point)
		&& !strcmp(a_o->opts, a_n->opts) && !strcmp(a_o->fstype, a_n->fstype) && !strcmp(a_o->source, a_n->source);
}

static	int	s_mnt_same_head	(const OLD$MNT *a_o, const VBK$MNTLINE *a_n)
{
	return	(a_o->ma == a_n->major) && (a_o->mi == a_n->minor) && !strcmp(a_o->point, a_n->point) && !strcmp(a_o->opts, a_n->opts);
}

static	OLD$MNT		s_om;
static	VBK$MNTLINE	s_nm;

/* One legitimate line: both forms, both codes, identical */
static	void	s_mnt_legit_one	(const char *a_line, const char *a_from)
{
size_t	l_len = strlen(a_line), l_pos;
int	l_old, l_sts;

	memset(&s_om, 0, sizeof(s_om));
	memset(&s_nm, 0, sizeof(s_nm));
	l_old	= s_old_mntfull(a_line, &s_om);
	l_sts	= vbk$scn_mountinfo(a_line, l_len, VBK$K_MNT_FULL, &s_nm, &l_pos);
	$CHECK(l_old && (1 & l_sts) && s_mnt_same_full(&s_om, &s_nm), "%s FULL \"%s\": old %d, new sts %#x pos %zu, same %d", a_from,
		s_show(a_line, l_len), l_old, l_sts, l_pos, s_mnt_same_full(&s_om, &s_nm));

	memset(&s_om, 0, sizeof(s_om));
	memset(&s_nm, 0, sizeof(s_nm));
	l_old	= s_old_mnthead(a_line, &s_om);
	l_sts	= vbk$scn_mountinfo(a_line, l_len, VBK$K_MNT_HEAD, &s_nm, &l_pos);
	$CHECK(l_old && (1 & l_sts) && s_mnt_same_head(&s_om, &s_nm), "%s HEAD \"%s\": old %d, new sts %#x pos %zu", a_from,
		s_show(a_line, l_len), l_old, l_sts, l_pos);
}

/*
**  The check of /PHYSICAL (VBK$SCN_MNTSTATE): a legitimate line gives the same answer as before for
**  its own device and for another one; a line the strict scan cannot read is never "not mounted"
**  for its device (the old code took an over-long mount point, so the device stayed refused).
*/
static	void	s_mntstate_legit_one	(const char *a_line, const char *a_from)
{
OLD$MNT	l_m;
char	l_where [4096];
int	l_old, l_new;

	if ( !s_old_mnthead(a_line, &l_m) )
		return;

	l_old	= s_old_mntstate(a_line, l_m.ma, l_m.mi);
	l_new	= vbk$scn_mntstate(a_line, strlen(a_line), 0, l_m.ma, l_m.mi, l_where, sizeof(l_where));
	$CHECK((l_old == l_new) && (l_new != 0) && !strcmp(l_where, l_m.point), "%s mntstate own \"%s\": old %d new %d where \"%s\"",
		a_from, s_show(a_line, strlen(a_line)), l_old, l_new, s_show(l_where, strlen(l_where)));

	l_old	= s_old_mntstate(a_line, l_m.ma, l_m.mi + 1);
	l_new	= vbk$scn_mntstate(a_line, strlen(a_line), 0, l_m.ma, l_m.mi + 1, l_where, sizeof(l_where));
	$CHECK((l_old == 0) && (l_new == 0), "%s mntstate other \"%s\": old %d new %d", a_from, s_show(a_line, strlen(a_line)), l_old, l_new);
}

static	void	s_test_mntstate	(void)
{
static	char	l_big [16384];
char	l_fld [9000], l_where [4096];
int	l_old, l_new;

	printf("the mounted check of /PHYSICAL (vbkphy.c): fail closed\n");

	for ( unsigned i = 0; i < sizeof(s_mnt_legit) / sizeof(s_mnt_legit [0]); i++ )
		s_mntstate_legit_one(s_mnt_legit [i], "sample");

	/* A mount point over 4095 bytes on 8:1, read-write: the old code took it (the point split) - mounted */
	memset(l_fld, 'p', 4500);
	l_fld [0] = '/';
	l_fld [4500] = '\0';
	snprintf(l_big, sizeof(l_big), "1 2 8:1 / %s rw - ext4 /dev/sda1 rw\n", l_fld);
	l_old	= s_old_mntstate(l_big, 8, 1);
	l_new	= vbk$scn_mntstate(l_big, strlen(l_big), 0, 8, 1, l_where, sizeof(l_where));
	/* The old code saw a part of the point as the options: 1, read-only - a save let through; now 2, refused */
	$CHECK((l_old != 0) && (l_new == 2), "over-long point, own device: old %d new %d (must stay refused)", l_old, l_new);
	printf("  over-long mount point of 8:1: old %d, new %d \"%s\"\n", l_old, l_new, l_where);

	/* The same read-only: the old code said 1 (a restore refused); the new says 2 (both refused) - never 0 */
	snprintf(l_big, sizeof(l_big), "1 2 8:1 / %s ro - ext4 /dev/sda1 rw\n", l_fld);
	l_old	= s_old_mntstate(l_big, 8, 1);
	l_new	= vbk$scn_mntstate(l_big, strlen(l_big), 0, 8, 1, l_where, sizeof(l_where));
	$CHECK((l_old == 1) && (l_new == 2), "over-long point read-only, own device: old %d new %d", l_old, l_new);

	/* ... of another device: skipped by both */
	l_new	= vbk$scn_mntstate(l_big, strlen(l_big), 0, 8, 2, l_where, sizeof(l_where));
	$CHECK(l_new == 0, "over-long point, another device: new %d", l_new);

	/* Options over 1023 bytes on 8:1 */
	memset(l_fld, 'o', 1500);
	l_fld [0] = 'r';
	l_fld [1] = 'w';
	l_fld [2] = ',';
	l_fld [1500] = '\0';
	snprintf(l_big, sizeof(l_big), "1 2 8:1 / /m %s - ext4 /dev/sda1 rw\n", l_fld);
	l_old	= s_old_mntstate(l_big, 8, 1);
	l_new	= vbk$scn_mntstate(l_big, strlen(l_big), 0, 8, 1, l_where, sizeof(l_where));
	$CHECK((l_old == 2) && (l_new == 2), "over-long options, own device: old %d new %d", l_old, l_new);

	/* A device that cannot be read at all: any device counts as mounted - refused loudly, never let through */
	for ( unsigned i = 0; i < sizeof(s_mnt_hostile) / sizeof(s_mnt_hostile [0]); i++ )
		{
		if ( !s_mnt_hostile [i].headbad )
			continue;

		l_old	= s_old_mntstate(s_mnt_hostile [i].line, 98, 0);
		l_new	= vbk$scn_mntstate(s_mnt_hostile [i].line, strlen(s_mnt_hostile [i].line), 0, 98, 0, l_where, sizeof(l_where));
		$CHECK(l_new >= l_old, "hostile \"%s\" weaker than before: old %d new %d", s_show(s_mnt_hostile [i].line,
			strlen(s_mnt_hostile [i].line)), l_old, l_new);
		}

	/*
	**  A line longer than the 8 KB fgets() buffer of vbkphy.c, read as vbkphy.c reads it: a mount
	**  point of 8170 bytes puts the cut inside the options, "rw" comes as "r".  The old code (and
	**  the head scan alone) said read-only; the head of a cut line must say read-write.
	*/
	{
	FILE	*l_tf;
	char	l_buf [8192];
	size_t	l_len;
	int	l_cut, l_first = 1, l_seen = 0;

	memset(l_fld, 'q', 8170);
	l_fld [0] = '/';
	l_fld [8170] = '\0';

	if ( (l_tf = tmpfile()) )
		{
		fprintf(l_tf, "1 2 8:1 / %s rw,relatime - ext4 /dev/sda1 rw\n", l_fld);
		fprintf(l_tf, "3 2 8:5 / /other rw - ext4 /dev/sda5 rw\n");
		rewind(l_tf);

		while ( fgets(l_buf, sizeof(l_buf), l_tf) )
			{
			l_len	= strlen(l_buf);
			l_cut	= (l_len > 0) && (l_buf [l_len - 1] != '\n');

			if ( l_first )
				{
				l_first	= 0;
				$CHECK(l_cut, "the test line is not cut by the 8 KB buffer");
				l_old	= s_old_mntstate(l_buf, 8, 1);
				l_new	= vbk$scn_mntstate(l_buf, l_len, l_cut, 8, 1, l_where, sizeof(l_where));
				$CHECK(l_new == 2, "cut line of 8:1: new %d (old %d) - must be 2", l_new, l_old);
				printf("  head of a cut line of 8:1 (options cut): old %d, new %d \"%s\"\n", l_old, l_new, l_where);
				l_new	= vbk$scn_mntstate(l_buf, l_len, l_cut, 8, 5, l_where, sizeof(l_where));
				$CHECK(l_new == 0, "cut line of 8:1 asked for 8:5: new %d - its device is readable, not it", l_new);
				l_seen++;
				}
			}

		fclose(l_tf);
		}

	$CHECK(l_seen == 1, "the cut line was not seen");

	/* A cut inside the device itself: unknown, so any device counts as mounted */
	l_new	= vbk$scn_mntstate("1 2 8:", 6, 1, 8, 5, l_where, sizeof(l_where));
	$CHECK(l_new == 2, "cut inside the device: new %d", l_new);
	l_new	= vbk$scn_mntstate("1 2 8:1 / /mnt r", 16, 1, 8, 1, l_where, sizeof(l_where));
	$CHECK(l_new == 2, "cut \"r\" of own device: new %d", l_new);
	l_new	= vbk$scn_mntstate("1 2 8:1 / /mnt r", 16, 0, 8, 1, l_where, sizeof(l_where));
	$CHECK(l_new == 1, "the same, a whole line \"r\" (read-only by the options): new %d", l_new);
	}
}

/*
**  /IMAGE (VBK$SCN_MNTLINE): a line not read in full still gives its device and point, so the
**  lookup refuses it instead of taking the mount underneath
*/
static	void	s_test_mntline	(void)
{
static	char	l_big [16384];
char	l_fld [6000];
int	l_how;

	printf("the mount lookup of /IMAGE (vbkimg.c)\n");

	l_how	= vbk$scn_mntline(s_mnt_legit [2], strlen(s_mnt_legit [2]), 0, &s_nm);
	$CHECK((l_how == 1) && !strcmp(s_nm.fstype, "ext4") && !strcmp(s_nm.point, "/"), "a whole line: %d", l_how);

	/* A type of 64 bytes */
	memset(l_fld, 't', 64);
	l_fld [64] = '\0';
	snprintf(l_big, sizeof(l_big), "1 2 8:1 / /mnt/data rw - %s /dev/sda1 rw\n", l_fld);
	l_how	= vbk$scn_mntline(l_big, strlen(l_big), 0, &s_nm);
	$CHECK((l_how == 2) && !strcmp(s_nm.point, "/mnt/data") && (s_nm.major == 8) && (s_nm.minor == 1) && !s_nm.fstype [0],
		"a type of 64: %d point \"%s\"", l_how, s_nm.point);

	/* A source of 4096 bytes */
	memset(l_fld, 's', 4096);
	l_fld [0] = '/';
	l_fld [4096] = '\0';
	snprintf(l_big, sizeof(l_big), "1 2 8:1 / /mnt/data rw - ext4 %s rw\n", l_fld);
	l_how	= vbk$scn_mntline(l_big, strlen(l_big), 0, &s_nm);
	$CHECK((l_how == 2) && !strcmp(s_nm.point, "/mnt/data") && !s_nm.source [0], "a source of 4096: %d", l_how);

	/* The head of a cut line: its device and point, nothing more */
	l_how	= vbk$scn_mntline("1 2 8:1 / /mnt/data rw - ext4 /dev/sd", 37, 1, &s_nm);
	$CHECK((l_how == 2) && !strcmp(s_nm.point, "/mnt/data"), "a cut line: %d", l_how);

	/* A head that cannot be read: not even the point - skipped, logged */
	l_how	= vbk$scn_mntline("x 2 8:1 / /mnt/data rw - ext4 /dev/sda1 rw\n", 43, 0, &s_nm);
	$CHECK(l_how == 0, "a bad head: %d", l_how);
}

/* One hostile line: refused by the new code without a write past a field; what the old code took */
static	void	s_mnt_hostile_one	(const char *a_line, size_t a_len, int a_what, const char *a_why)
{
size_t	l_pos = 0;
int	l_old, l_sts;

	memset(&s_om, 0, sizeof(s_om));
	memset(&s_nm, 0x5a, sizeof(s_nm));
	l_old	= (a_what == VBK$K_MNT_FULL) ? s_old_mntfull(a_line, &s_om) : s_old_mnthead(a_line, &s_om);
	l_sts	= vbk$scn_mountinfo(a_line, a_len, a_what, &s_nm, &l_pos);

	/* NUL-terminated strings inside their places, whatever was stored */
	$CHECK(!(1 & l_sts) && (l_pos <= a_len), "%s %s \"%s\" not refused: sts %#x pos %zu", a_why, a_what ? "FULL" : "HEAD",
		s_show(a_line, a_len), l_sts, l_pos);

	if ( l_old )
		{
		printf("  INTENDED mountinfo %s %s \"%s\": old took it (dev %u:%u point \"%s\"), new refuses at column %zu (%s)\n",
			a_why, a_what ? "FULL" : "HEAD", s_show(a_line, a_len), s_om.ma, s_om.mi, s_show(s_om.point, strlen(s_om.point)),
			l_pos + 1, vbk$scn_why(l_sts));
		s_nintended++;
		}
}

static	void	s_test_mountinfo	(const char *a_file)
{
FILE	*l_f;
char	l_line [8192];
static	char	l_big [16384];
int	l_n = 0;

	printf("mountinfo (vbkimg.c FULL, vbkphy.c HEAD)\n");

	for ( unsigned i = 0; i < sizeof(s_mnt_legit) / sizeof(s_mnt_legit [0]); i++ )
		s_mnt_legit_one(s_mnt_legit [i], "sample");

	if ( (l_f = fopen(a_file, "re")) )
		{
		while ( fgets(l_line, sizeof(l_line), l_f) )
			{
			s_mnt_legit_one(l_line, a_file);
			s_mntstate_legit_one(l_line, a_file);
			l_n++;
			}

		fclose(l_f);
		}

	printf("  %d lines of %s compared\n", l_n, a_file);

	for ( unsigned i = 0; i < sizeof(s_mnt_hostile) / sizeof(s_mnt_hostile [0]) - 1; i++ )
		{
		s_mnt_hostile_one(s_mnt_hostile [i].line, strlen(s_mnt_hostile [i].line), VBK$K_MNT_FULL, "hostile");

		if ( s_mnt_hostile [i].headbad )
			s_mnt_hostile_one(s_mnt_hostile [i].line, strlen(s_mnt_hostile [i].line), VBK$K_MNT_HEAD, "hostile");
		}

	/* The last one is no refusal: a blank is a tab or a space to "!." as to sscanf() - the same fields by both */
	s_mnt_legit_one(s_mnt_hostile [sizeof(s_mnt_hostile) / sizeof(s_mnt_hostile [0]) - 1].line, "tab");

	/* The embedded NUL with its length given: the new code sees the NUL and refuses */
	{
	static const char	l_nul [] = "36 35 98:0 / /m rw - ext4 /dev/x rw\0 hidden\n";
	size_t	l_pos;
	int	l_sts;

	l_sts	= vbk$scn_mountinfo(l_nul, sizeof(l_nul) - 1, VBK$K_MNT_FULL, &s_nm, &l_pos);
	$CHECK(1 & l_sts, "NUL after the super options, length given: sts %#x (the super options are not looked at)", l_sts);
	l_sts	= vbk$scn_mountinfo("36 35 98:0 /\0x /m rw - e /d rw", 30, VBK$K_MNT_FULL, &s_nm, &l_pos);
	$CHECK(!(1 & l_sts), "NUL inside the root, length given: sts %#x", l_sts);
	}

	/* Overlong fields: the root, the point (> 4095), the options (> 1023), the type (> 63), the source (> 4095) */
	{
	char	l_fld [6000];
	/* The format an array, not a pointer: GCC under -fsanitize took the pointer for one that may be NULL (-Wformat-truncation) */
	struct	{ char fmt [64]; size_t len; int what; } l_tbl [] = {
		{ "1 2 8:1 %s /m rw - ext4 /dev/x rw\n",	4096,	VBK$K_MNT_FULL },
		{ "1 2 8:1 / %s rw - ext4 /dev/x rw\n",	4096,	VBK$K_MNT_FULL },
		{ "1 2 8:1 / %s rw - ext4 /dev/x rw\n",	4096,	VBK$K_MNT_HEAD },
		{ "1 2 8:1 / /m %s - ext4 /dev/x rw\n",	1024,	VBK$K_MNT_FULL },
		{ "1 2 8:1 / /m %s - ext4 /dev/x rw\n",	1024,	VBK$K_MNT_HEAD },
		{ "1 2 8:1 / /m rw - %s /dev/x rw\n",		64,	VBK$K_MNT_FULL },
		{ "1 2 8:1 / /m rw - ext4 %s rw\n",		4096,	VBK$K_MNT_FULL },
		};

	for ( unsigned i = 0; i < sizeof(l_tbl) / sizeof(l_tbl [0]); i++ )
		{
		memset(l_fld, 'a', l_tbl [i].len);
		l_fld [0] = '/';
		l_fld [l_tbl [i].len] = '\0';

		if ( (size_t) snprintf(l_big, sizeof(l_big), l_tbl [i].fmt, l_fld) >= sizeof(l_big) )
			{
			printf("  FAIL: the overlong line of case %u does not fit its buffer\n", i);
			s_fail++;
			continue;
			}

		s_mnt_hostile_one(l_big, strlen(l_big), l_tbl [i].what, "overlong");

		/* One byte less fits: identical by both */
		l_fld [l_tbl [i].len - 1] = '\0';
		snprintf(l_big, sizeof(l_big), l_tbl [i].fmt, l_fld);
		s_mnt_legit_one(l_big, "longest");
		}
	}

	/* A root of any length is no refusal for HEAD: it is checked, not kept (sscanf() %*s took it too) */
	{
	char	l_fld [6000];
	size_t	l_pos;
	int	l_sts;

	memset(l_fld, 'r', 5000);
	l_fld [0] = '/';
	l_fld [5000] = '\0';
	snprintf(l_big, sizeof(l_big), "1 2 8:1 %s /m rw - ext4 /dev/x rw\n", l_fld);
	memset(&s_om, 0, sizeof(s_om));
	l_sts	= vbk$scn_mountinfo(l_big, strlen(l_big), VBK$K_MNT_HEAD, &s_nm, &l_pos);
	$CHECK(s_old_mnthead(l_big, &s_om) && (1 & l_sts) && s_mnt_same_head(&s_om, &s_nm), "HEAD, a root of 5000: sts %#x", l_sts);
	}

	/* Every prefix of a real line: refused or taken, never a write out of place (the sanitizers watch) */
	{
	const char	*l_s = s_mnt_legit [5];
	size_t		l_pos;

	for ( size_t n = 0; n < strlen(l_s); n++ )
		{
		(void) vbk$scn_mountinfo(l_s, n, VBK$K_MNT_FULL, &s_nm, &l_pos);
		$CHECK(l_pos <= n, "prefix %zu: pos %zu", n, l_pos);
		}
	}
}


/*
**  /proc/swaps: the kernel's header and lines (swap_show() of mm/swapfile.c) and this machine's
*/
static	const char *	s_swap_legit [] = {
	"Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n",
	"/dev/sda2                               partition\t8388604\t\t0\t\t-2\n",
	"/swapfile                               file\t\t2097148\t\t0\t\t-3\n",
	"/dev/dm-1                               partition\t1000\t\t0\t\t-2",
	"/mnt/a\\040b/swap file\t\t1\t\t0\t\t5\r\n",
	"/x\n",
	"/x",
	" /dev/sda2 partition\n",						/* Leading blanks: sscanf() skipped them, so does "!0_" */
	"\t/dev/sda2 partition\n",
	};

static	const char *	s_swap_hostile [] = {
	"", "\n", "\t\n"
	};

static	void	s_test_swaps	(void)
{
char	l_old [4096], l_new [4096], l_line [4096];
static	char	l_big [8192];
FILE	*l_f;
int	l_o, l_n, l_cnt = 0;

	printf("swaps (vbkphy.c)\n");

	for ( unsigned i = 0; i < sizeof(s_swap_legit) / sizeof(s_swap_legit [0]); i++ )
		{
		l_o	= s_old_swap(s_swap_legit [i], l_old);
		l_n	= (1 & vbk$scn_word(s_swap_legit [i], strlen(s_swap_legit [i]), l_new, sizeof(l_new), NULL)) && (l_new [0] == '/');
		$CHECK((l_o == l_n) && (!l_o || !strcmp(l_old, l_new)), "swap \"%s\": old %d \"%s\", new %d \"%s\"",
			s_show(s_swap_legit [i], strlen(s_swap_legit [i])), l_o, l_o ? l_old : "", l_n, l_n ? l_new : "");
		}

	if ( (l_f = fopen("/proc/swaps", "re")) )
		{
		while ( fgets(l_line, sizeof(l_line), l_f) )
			{
			l_o	= s_old_swap(l_line, l_old);
			l_n	= (1 & vbk$scn_word(l_line, strlen(l_line), l_new, sizeof(l_new), NULL)) && (l_new [0] == '/');
			$CHECK((l_o == l_n) && (!l_o || !strcmp(l_old, l_new)), "/proc/swaps \"%s\"", s_show(l_line, strlen(l_line)));
			l_cnt++;
			}

		fclose(l_f);
		}

	printf("  %d lines of /proc/swaps compared\n", l_cnt);

	for ( unsigned i = 0; i < sizeof(s_swap_hostile) / sizeof(s_swap_hostile [0]); i++ )
		{
		l_o	= s_old_swap(s_swap_hostile [i], l_old);
		l_n	= (1 & vbk$scn_word(s_swap_hostile [i], strlen(s_swap_hostile [i]), l_new, sizeof(l_new), NULL)) && (l_new [0] == '/');
		$CHECK(!l_n, "swap \"%s\" not refused", s_show(s_swap_hostile [i], strlen(s_swap_hostile [i])));

		if ( l_o )
			{
			printf("  INTENDED swap \"%s\": old took \"%s\", new refuses\n", s_show(s_swap_hostile [i], strlen(s_swap_hostile [i])), l_old);
			s_nintended++;
			}
		}

	/* The longest name that fits (4095) by both; one longer refused (sscanf() cut it to 4095) */
	memset(l_big, 'w', 4095);
	l_big [0] = '/';
	strcpy(l_big + 4095, " partition\t1\t\t0\t\t-2\n");
	l_o	= s_old_swap(l_big, l_old);
	l_n	= (1 & vbk$scn_word(l_big, strlen(l_big), l_new, sizeof(l_new), NULL)) && (l_new [0] == '/');
	$CHECK(l_o && l_n && !strcmp(l_old, l_new), "swap of 4095: old %d new %d", l_o, l_n);

	memset(l_big, 'w', 5000);
	l_big [0] = '/';
	strcpy(l_big + 5000, " partition\t1\t\t0\t\t-2\n");
	l_o	= s_old_swap(l_big, l_old);
	l_n	= (1 & vbk$scn_word(l_big, strlen(l_big), l_new, sizeof(l_new), NULL)) && (l_new [0] == '/');
	$CHECK(!l_n, "swap of 5000 not refused");
	printf("  INTENDED swap of 5000 bytes: old took its first %zu bytes, new refuses\n", l_o ? strlen(l_old) : (size_t) 0);
	s_nintended++;
}


int	main	(
		int		argc,
		char **		argv
			)
{
	s_test_size();
	s_test_uid();
	s_test_env();
	s_test_mountinfo(argc > 1 ? argv [1] : "/proc/self/mountinfo");
	s_test_mntstate();
	s_test_mntline();
	s_test_swaps();

	printf("%d checks, %d failures, %d intended refusals of what the old code took\n", s_nchk, s_fail, s_nintended);

	return	s_fail ? 1 : 0;
}
