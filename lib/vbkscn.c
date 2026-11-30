#define	__MODULE__	"VBKSCN"
#define	__IDENT__	"X.01-26"
#define	__REV__		"1.26.0"

/*
**++
**
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	vbkscn.c
**
**  ABSTRACT:	The texts the utility reads from outside, parsed by $SCAN_FAO
**		of StarLet 1.9.1 instead of strtoul(), strtol(), strtoull()
**		and sscanf(): the numbers of the qualifiers, the numbers of
**		the environment, the lines of /proc/self/mountinfo and of
**		/proc/swaps.
**
**  DESCRIPTION: Strict: no blank skipped by itself, no sign on an unsigned
**		number, no "0x", no junk after a value, nothing that wraps
**		around.  What the old code took in silence and turned into
**		another number is refused here, with the column where it went
**		wrong; what a legitimate producer writes (the kernel, a user
**		who follows the manual) is taken as before, to the same
**		values - test/scan.c holds the old code and checks both.
**
**		Not here: the CLI$K_NUM qualifiers (/BLOCK_SIZE, /GROUP_SIZE,
**		/PARITY, /LEVEL).  The CLI has checked them already, whole and
**		in its own language - decimal, 0x hexadecimal, 0 octal - and
**		strtoull(.., 0) reads them in the same language.
**
**		The interpreter $SCAN_FAO, not a compiled program: every text
**		here is parsed once an operation (a qualifier, a variable) or
**		a few hundred times at most (the mounts of /PHYSICAL and
**		/IMAGE), and the routines keep no state - any thread may call.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  29-NOV-2026
**
**  MODIFICATION HISTORY:
**
**	X.01-26		29-NOV-2026	RRL
**		Initial version.
**
**--
*/

#include	<stdint.h>
#include	<stddef.h>
#include	<string.h>

#ifndef	__FAC__
#define	__FAC__		"VBACKUP"
#endif

#include	"utility_routines.h"
#include	"starlet.h"

#include	"vbkscn.h"


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A decimal number, 0 to <a_max>, the whole text: what strtoul(.., 10)
**	with a check of the end pointer read (/BY_OWNER), less a leading blank,
**	a sign and a value that wrapped around.  Leading zeros are allowed and
**	decimal ("007" is 7), as to strtoul(.., 10).
**
**  FORMAL PARAMETERS:
**
**	a_str, a_len	The text
**	a_max		The largest value taken
**	a_val		Receives the number (untouched on a failure)
**	a_pos		Receives the offset where the scan stopped; may be NULL
**
**  RETURN VALUE:
**	STS$K_SUCCESS, or a FAO$K_* condition of $SCAN_FAO.
**--
*/
int	vbk$scn_dec	(
	const	char *		a_str,
		size_t		a_len,
		uint64_t	a_max,
		uint64_t *	a_val,
		size_t *	a_pos
			)
{
uint64_t	l_v = 0;
int		l_sts;

	/* Into a local: a junk tail (FAO$K_TRAIL) comes after the field has been stored */
	if ( 1 & (l_sts = $SCAN_FAO("!UQ{#,#}", a_str, a_len, a_pos, 0, a_max, $U64(&l_v))) )
		*a_val	= l_v;

	return	l_sts;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A size of /VOLUME_SIZE: decimal bytes, optionally followed by K, M, G
**	or T (binary multiples) and an optional B, either case: 4G, 4GB, 4gb,
**	100K, 1048576, 1048576B.  The digits by $SCAN_FAO, the suffix by a
**	table: the directives have no optional field.  A value that does not
**	fit 64 bits once multiplied is refused at its first digit (the old
**	code shifted it and kept what was left).
**
**  FORMAL PARAMETERS:
**
**	a_str, a_len	The text
**	a_size		Receives the size in bytes (untouched on a failure)
**	a_pos		Receives the offset where the scan stopped; may be NULL
**
**  RETURN VALUE:
**	STS$K_SUCCESS, or a FAO$K_* condition: FAO$K_TRAIL for a suffix that
**	is not one of the above, FAO$K_RANGE for the overflow.
**--
*/
int	vbk$scn_size	(
	const	char *		a_str,
		size_t		a_len,
		uint64_t *	a_size,
		size_t *	a_pos
			)
{
static	const struct	{
	const char	*sfx;
	uint8_t		len, shift;
	} s_tbl [] = {
	{ "",	0, 0 },		{ "B",	1, 0 },
	{ "K",	1, 10 },	{ "KB",	2, 10 },
	{ "M",	1, 20 },	{ "MB",	2, 20 },
	{ "G",	1, 30 },	{ "GB",	2, 30 },
	{ "T",	1, 40 },	{ "TB",	2, 40 }
	};
uint64_t	l_v = 0;
size_t		l_pos = 0, l_left;
int		l_sts;

	if ( !(1 & (l_sts = $SCAN_FAO("!UQ!+", a_str, a_len, &l_pos, $U64(&l_v)))) )
		{
		if ( a_pos )
			*a_pos	= l_pos;

		return	l_sts;
		}

	l_left	= a_len - l_pos;

	for ( unsigned i = 0; i < sizeof(s_tbl) / sizeof(s_tbl [0]); i++ )
		{
		if ( (l_left != s_tbl [i].len) || !(1 & $SCAN_FAO(s_tbl [i].sfx, a_str + l_pos, l_left, NULL)) )
			continue;

		/* The literal of a control string matches either case: "gb" is "GB" */
		if ( l_v > (UINT64_MAX >> s_tbl [i].shift) )
			{
			if ( a_pos )
				*a_pos	= 0;

			return	FAO$K_RANGE;
			}

		*a_size	= l_v << s_tbl [i].shift;

		if ( a_pos )
			*a_pos	= a_len;

		return	STS$K_SUCCESS;
		}

	if ( a_pos )
		*a_pos	= l_pos;

	return	FAO$K_TRAIL;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	A number of a variable of the environment, a signed decimal from
**	<a_lo> to <a_hi>, the whole value: what strtol(.., 10) read, less a
**	blank, a '+', a junk tail and a value that saturated.  An unset or an
**	empty variable is no value, and no message.  A bad one is logged with
**	its column, and the caller keeps its default.
**
**  FORMAL PARAMETERS:
**
**	a_name		The name of the variable, for the message
**	a_val		Its value, getenv(); may be NULL
**	a_lo, a_hi	The limits
**	a_out		Receives the number (untouched unless STS$K_SUCCESS)
**
**  RETURN VALUE:
**	STS$K_SUCCESS	- a value, in <a_out>;
**	STS$K_WARN	- no value: unset or empty, nothing logged;
**	FAO$K_*		- a bad value, logged; the default stands.
**--
*/
int	vbk$scn_env	(
	const	char *		a_name,
	const	char *		a_val,
		int64_t		a_lo,
		int64_t		a_hi,
		int64_t *	a_out
			)
{
size_t	l_len, l_pos = 0;
int64_t	l_v = 0;
int	l_sts;

	if ( !a_val || !*a_val )
		return	STS$K_WARN;

	l_len	= strlen(a_val);

	/* Into a local: a junk tail (FAO$K_TRAIL) comes after the field has been stored */
	if ( 1 & (l_sts = $SCAN_FAO("!SQ{#,#}", a_val, l_len, &l_pos, a_lo, a_hi, $S64(&l_v))) )
		*a_out	= l_v;
	else	$LOG_FAO(STS$K_WARN, "!AZ=\"!AZ\": column !UL - !AZ, the default is taken", a_name, a_val, (unsigned) l_pos + 1,
			vbk$scn_why(l_sts));

	return	l_sts;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	One line of /proc/self/mountinfo, as the kernel writes it (show_mountinfo()
**	of fs/proc_namespace.c: "%i %i %u:%u " the root, the point, the options,
**	the optional fields, " - ", the type, the source, the super options), with
**	the single blanks it puts between the fields.  The two mount IDs are checked
**	as numbers and not kept.
**
**	VBK$K_MNT_HEAD: the root is checked, any length, and not kept; nothing after
**	the options is looked at.  VBK$K_MNT_FULL: the root is kept, and after the
**	first " - " the type and the source; between them any blanks, as sscanf()
**	took them - an empty source (a mount of "") gives the super options as the
**	source, as before.  The escapes (\040) are left to the caller.
**
**  FORMAL PARAMETERS:
**
**	a_line, a_len	The line, its LF or CR LF included or not
**	a_what		VBK$K_MNT_HEAD or VBK$K_MNT_FULL
**	a_mnt		Receives the fields; on a failure, those before the bad one
**	a_pos		Receives the offset where the scan stopped; may be NULL
**
**  RETURN VALUE:
**	STS$K_SUCCESS, or a FAO$K_* condition of $SCAN_FAO (FAO$K_TOOLONG for a
**	field longer than its place in VBK$MNTLINE, where sscanf() split it);
**	FAO$K_NOMATCH at the end of the line when VBK$K_MNT_FULL finds no " - ".
**--
*/
int	vbk$scn_mountinfo	(
	const	char *		a_line,
		size_t		a_len,
		int		a_what,
		VBK$MNTLINE *	a_mnt,
		size_t *	a_pos
			)
{
const char *	l_dash;
size_t		l_pos = 0, l_tail = 0;
int		l_sts;

	if ( a_what == VBK$K_MNT_HEAD )
		l_sts	= $SCAN_FAO("!-UL !-UL !UL:!UL !-AS !AZ !AZ!+", a_line, a_len, &l_pos, $U32(&a_mnt->major), $U32(&a_mnt->minor),
				sizeof(a_mnt->point), $CHARP(a_mnt->point), sizeof(a_mnt->opts), $CHARP(a_mnt->opts));
	else	l_sts	= $SCAN_FAO("!-UL !-UL !UL:!UL !AZ !AZ !AZ!+", a_line, a_len, &l_pos, $U32(&a_mnt->major), $U32(&a_mnt->minor),
				sizeof(a_mnt->root), $CHARP(a_mnt->root), sizeof(a_mnt->point), $CHARP(a_mnt->point),
				sizeof(a_mnt->opts), $CHARP(a_mnt->opts));

	if ( !(1 & l_sts) || (a_what == VBK$K_MNT_HEAD) )
		{
		if ( a_pos )
			*a_pos	= l_pos;

		return	l_sts;
		}

	/* After the optional fields (none or more words), " - ": the type and the source */
	for ( l_dash = NULL; l_pos + 3 <= a_len; l_pos++ )
		if ( !memcmp(a_line + l_pos, " - ", 3) )
			{
			l_dash	= a_line + l_pos + 3;
			break;
			}

	if ( !l_dash )
		{
		if ( a_pos )
			*a_pos	= a_len;

		return	FAO$K_NOMATCH;
		}

	l_pos	+= 3;
	l_sts	= $SCAN_FAO("!AZ!_!AZ!.!+", l_dash, a_len - l_pos, &l_tail, sizeof(a_mnt->fstype), $CHARP(a_mnt->fstype),
			sizeof(a_mnt->source), $CHARP(a_mnt->source));

	if ( a_pos )
		*a_pos	= l_pos + l_tail;

	return	l_sts;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	One line of /proc/self/mountinfo for /IMAGE (vbkimg.c), which looks a mount
**	up by its point or by its device and then takes its type, source and options.
**	A line that cannot be read in full must not be skipped in silence: the mount
**	underneath, or none, would be taken for it.  So when the full scan fails (a
**	type over 63 bytes, a source over 4095), or the line is only the head of one
**	longer than the caller's buffer (a_cut), the head alone is scanned: its device
**	and mount point still say whether it is the mount looked for, and the caller
**	refuses it then.  Each such line is logged with its column.
**
**  FORMAL PARAMETERS:
**
**	a_line, a_len	The line
**	a_cut		!0 - the head of a line longer than the caller's buffer
**	a_mnt		Receives the fields: all of them (1), or the device and the
**			point only (2)
**
**  RETURN VALUE:
**	1 - read in full; 2 - only the device and the point are known; 0 - not even
**	those (logged).
**--
*/
int	vbk$scn_mntline	(
	const	char *		a_line,
		size_t		a_len,
		int		a_cut,
		VBK$MNTLINE *	a_mnt
			)
{
size_t	l_pos = 0, l_hpos = 0;
int	l_sts = FAO$K_EOS, l_hsts;

	if ( !a_cut && (1 & (l_sts = vbk$scn_mountinfo(a_line, a_len, VBK$K_MNT_FULL, a_mnt, &l_pos))) )
		return	1;

	if ( a_cut )
		l_pos	= a_len;

	if ( 1 & (l_hsts = vbk$scn_mountinfo(a_line, a_len, VBK$K_MNT_HEAD, a_mnt, &l_hpos)) )
		{
		a_mnt->root [0] = a_mnt->fstype [0] = a_mnt->source [0] = '\0';

		$LOG_FAO(STS$K_WARN, "/proc/self/mountinfo: the line of !AZ (device !UL:!UL) not read in full at column !UL - !AZ (status !XL)",
			a_mnt->point, a_mnt->major, a_mnt->minor, (unsigned) l_pos + 1, vbk$scn_why(l_sts), l_sts);

		return	2;
		}

	$LOG_FAO(STS$K_WARN, "/proc/self/mountinfo: a line skipped at column !UL - !AZ (status !XL)", (unsigned) l_hpos + 1,
		vbk$scn_why(l_hsts), l_hsts);

	return	0;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	What one line of /proc/self/mountinfo says of the device <a_major>:<a_minor>
**	for the check of /PHYSICAL (vbkphy.c): not this device, mounted read-only,
**	or mounted read-write - the options of this mount (field 6) begin with "rw".
**
**	The check guards a device against a save or a restore while it is mounted,
**	so a line that cannot be read in full never means "not mounted": when the
**	device of the line is still readable and is this one, or when even the device
**	cannot be read, the answer is 2 - mounted read-write, as far as anyone can
**	tell - and the line is logged with its column.  So is the head of a line
**	longer than the caller's buffer (a_cut): its options may be cut short.  The old sscanf() took a few
**	lines that the strict scan refuses (an over-long mount point or options); they
**	must keep the device out of reach, not let it through.
**
**  FORMAL PARAMETERS:
**
**	a_line, a_len	The line
**	a_cut		!0 - only the head of a line longer than the caller's buffer
**			(no line end in it): a field may be cut anywhere ("rw" read
**			as "r"), so it is never taken as read; the device decides
**	a_major, a_minor The device
**	a_where, a_wsz	Receives the mount point (or a word on an unreadable line) when
**			the answer is 1 or 2
**
**  RETURN VALUE:
**	0 - not this device; 1 - mounted read-only; 2 - mounted read-write, or unknown.
**--
*/
int	vbk$scn_mntstate	(
	const	char *		a_line,
		size_t		a_len,
		int		a_cut,
		uint32_t	a_major,
		uint32_t	a_minor,
		char *		a_where,
		size_t		a_wsz
			)
{
static	const char	s_unread [] = "(a line of /proc/self/mountinfo that cannot be read)";
VBK$MNTLINE	l_ln;
uint32_t	l_ma = 0, l_mi = 0;
size_t		l_pos = 0, l_dpos = 0;
int		l_sts, l_dsts;
const char	*l_opts = l_ln.opts;

	/* A cut line is unreadable, whatever the scan says of its head: FAO$K_EOS as the reason */
	if ( a_cut )
		{
		l_sts	= FAO$K_EOS;
		l_pos	= a_len;
		}
	else if ( 1 & (l_sts = vbk$scn_mountinfo(a_line, a_len, VBK$K_MNT_HEAD, &l_ln, &l_pos)) )
		{
		if ( (l_ln.major != a_major) || (l_ln.minor != a_minor) )
			return	0;

		if ( a_wsz )
			{
			a_where [0] = '\0';
			strncat(a_where, l_ln.point, a_wsz - 1);
			}

		return	(!strncmp(l_opts, "rw", 2) && ((l_opts [2] == ',') || !l_opts [2])) ? 2 : 1;
		}

	/* The device alone: another one's line may be skipped, this one's or an unknown one's may not */
	l_dsts	= $SCAN_FAO("!-UL !-UL !UL:!UL !+", a_line, a_len, &l_dpos, $U32(&l_ma), $U32(&l_mi));

	if ( (1 & l_dsts) && ((l_ma != a_major) || (l_mi != a_minor)) )
		{
		$LOG_FAO(STS$K_WARN, "/proc/self/mountinfo: a line of device !UL:!UL skipped at column !UL - !AZ (status !XL)",
			l_ma, l_mi, (unsigned) l_pos + 1, vbk$scn_why(l_sts), l_sts);

		return	0;
		}

	$LOG_FAO(STS$K_WARN, "/proc/self/mountinfo: a line not read at column !UL - !AZ (status !XL): device !UL:!UL taken for mounted read-write",
		(unsigned) l_pos + 1, vbk$scn_why(l_sts), l_sts, a_major, a_minor);

	if ( a_wsz )
		{
		a_where [0] = '\0';
		strncat(a_where, s_unread, a_wsz - 1);
		}

	return	2;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The first word of a line (/proc/swaps: the file name): after any blanks
**	(sscanf() skipped them too), to a blank, a line end or the end of the line,
**	at most <a_cap> - 1 bytes - a longer one is refused (sscanf("%4095s") cut
**	it, and the stat() of the cut name failed: the same "not swap" either way).
**
**  FORMAL PARAMETERS:
**
**	a_line, a_len	The line
**	a_word, a_cap	Receives the word, NUL-terminated
**	a_pos		Receives the offset where the scan stopped; may be NULL
**
**  RETURN VALUE:
**	STS$K_SUCCESS, or a FAO$K_* condition of $SCAN_FAO.
**--
*/
int	vbk$scn_word	(
	const	char *		a_line,
		size_t		a_len,
		char *		a_word,
		size_t		a_cap,
		size_t *	a_pos
			)
{
	return	$SCAN_FAO("!0_!AZ!.!+", a_line, a_len, a_pos, a_cap, $CHARP(a_word));
}


/*
**  A few words for a condition of $SCAN_FAO, for the messages of the callers
*/
const char *	vbk$scn_why	(
		int		a_sts
			)
{
	switch ( a_sts )
		{
		case	STS$K_SUCCESS:	return	"valid";
		case	FAO$K_RANGE:	return	"the number is out of range";
		case	FAO$K_TRAIL:	return	"junk after the value";
		case	FAO$K_EOS:	return	"the value is cut short";
		case	FAO$K_TOOLONG:	return	"a field is too long";
		case	FAO$K_NOMATCH:	return	"not in the expected form";
		}

	return	"not a decimal number (digits only: no blank, no sign, no 0x)";
}
