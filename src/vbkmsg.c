#define	__MODULE__	"VBKMSG"
#define	__IDENT__	"X.01-26ECO04"
#define	__REV__		"1.26.4"

/*
**++
**
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	vbkmsg.c
**
**  ABSTRACT:	The message catalogue of the facility and the services
**		every module shares: the count of the conditions signalled,
**		the completion code, strings, times, patterns, /CONFIRM and
**		the joining of a stored name to a directory.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  3-OCT-2026
**
**  MODIFICATION HISTORY:
**
**	X.01-26ECO04	29-NOV-2026	RRL
**		VBK$OPENMSG: a saveset that VBK$RD_OPEN did not open said one way for
**		every reader - NOTSAVESET, NOMEM (no memory: before, OPENIN or
**		NOTSAVESET) or OPENIN (TheWorks todo of 29-NOV-2026).
**
**	X.01-26ECO03	29-NOV-2026	RRL
**		VBK$SPECNAME, VBK$STDIN_NAMED: the name of the standard input in a
**		message - node::file when a saveset of another node comes through it
**		(before, "(standard input)").  NAMELOOKUP: what is done instead is a
**		parameter - a save keeps the numeric id only.  NOTREGULAR: /EXTRACT of
**		a file that is not a regular one, or of the second name of a hard link
**		(before, UNSUPP and then NOTFOUND).  VBK$RDEVENT: MISSVOL and WRONGVOL
**		name a pipe by VBK$SPECNAME (TheWorks todos of 29-NOV-2026).
**
**	X.01-26ECO02	29-NOV-2026	RRL
**		CATPLACE: /EXTRACT found a FILE record by reading the whole record
**		stream, not at the place its catalog entry gives (nothing lost).
**		NAMELOOKUP: the user or group database failed a lookup by name on a
**		restore (an error, not "no such name"): the numeric id saved is used
**		(TheWorks todo of 29-NOV-2026: small leftovers of 3c91f84).
**
**	X.01-26ECO01	29-NOV-2026	RRL
**		CATCOUNT: the catalog of a saveset holds another number of entries
**		than its TRAILER counts (NENTRIES).  VBK$TTY_CHECK: /CONFIRM is
**		refused at the start when there is no terminal to ask at - before,
**		VBK$CONFIRM took that for QUIT, and a save closed a short saveset as
**		complete (TheWorks todos of 29-NOV-2026).
**
**	X.01-26		29-NOV-2026	RRL
**		BADNUM: after IVQUAL, the column of the value where $SCAN_FAO
**		stopped and what is wrong there.
**
**	X01-22		 7-OCT-2026	RRL
**		NOTINSTREAM: the catalog names a file the record stream does not hold.
**
**	X01-19		 6-OCT-2026	RRL
**		ZCHECK: a record compressed that did not come back the same.
**
**	X01-18		 6-OCT-2026	RRL
**		XATTRSKIP: an extended attribute - a stream of NTFS - not saved.
**
**	X01-17		 6-OCT-2026	RRL
**		VBK$MKPATH: on Windows the names Windows takes for something else are
**		refused too (VBK$W_BADNAME): a stream, a device, a trailing dot.
**
**	X01-14		 5-OCT-2026	RRL
**		PARITYERR: the parity of a group disagrees, nothing of it rebuilt.
**
**	X01-13		 5-OCT-2026	RRL
**		VMSSAVESET, VMSNOCRC, VMSRAW: the savesets of OpenVMS BACKUP.
**
**	X01-11		 5-OCT-2026	RRL
**		BLKCOPIED, XFRSUMM, REMOTE, REMOTEERR.
**
**	X01-08		 5-OCT-2026	RRL
**		Every message in one form: what it is about first, as "Label:
**		value" pairs - File, Saveset, Device, Block, Volume, Files,
**		Bytes, errno - then " - " and the words.  The eye finds the
**		names and the numbers at once.
**
**	X01-07		 5-OCT-2026	RRL
**		STARTED, COMPLETED; $VBKFAOB, $VBKFAOP, $VBKFAOD - every text of
**		the utility through FAO (no printf); the questions of /CONFIRM.
**
**	X01-06		 5-OCT-2026	RRL
**		MAXPARM, NOKEY, WRONGKEY, KEYFILE, KEYMATCH, BLKFORGED, ENCRYPTED,
**		GLUED; the event BADTAG.
**
**	X01-03		 3-OCT-2026	RRL
**		FILLOST and UNNAMED: the files a damaged restore lost.  The
**		messages of /PHYSICAL, /IMAGE, /ORIGINAL and /DELETE.
**
**	X01-02		 3-OCT-2026	RRL
**		The messages of stage 2: the journal, /INCREMENTAL, the copy.
**
**	X01-01		 3-OCT-2026	RRL
**		Initial version.
**
**--
*/

#include	<stdarg.h>
#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<ctype.h>
#include	<errno.h>
#include	<fcntl.h>
#include	<unistd.h>
#include	<time.h>

#include	"vbkdef.h"

/*
**  The catalogue.  Each text is "NAME, FAO control string"; the envelope -
**  %VBACKUP-W-NAME - is put on by UTIL$PUTMSG_FAO.  The array is not const:
**  UTIL$INIMSG sorts it in place.
**
**  The parameters of the macro are named A_ on purpose: a designated
**  initializer is macro-expanded, and a parameter spelled like a member
**  of EMSG_RECORD would replace the member.
*/
#define	$VBKREC(a_sts, a_txt)	{ .sts = (int) (a_sts), .textl = (unsigned char) (sizeof(a_txt) - 1), .text = a_txt }

static	EMSG_RECORD	s_msgtab [] = {
	$VBKREC(VBACKUP$_NORMAL,	"NORMAL, normal successful completion"),
	$VBKREC(VBACKUP$_CREATED,	"CREATED, Volume: !AZ - created"),
	$VBKREC(VBACKUP$_SAVED,		"SAVED, File: !AZ - saved"),
	$VBKREC(VBACKUP$_RESTORED,	"RESTORED, File: !AZ - restored"),
	$VBKREC(VBACKUP$_COMPARED,	"COMPARED, File: !AZ - compared"),
	$VBKREC(VBACKUP$_SKIPPED,	"SKIPPED, File: !AZ - skipped: !AZ"),
	$VBKREC(VBACKUP$_FILEEXISTS,	"FILEEXISTS, File: !AZ - already exists, not restored"),
	$VBKREC(VBACKUP$_FILCHANGED,	"FILCHANGED, File: !AZ - changed while it was being saved"),
	$VBKREC(VBACKUP$_OPENIN,	"OPENIN, File: !AZ, errno: !SL - cannot be opened as input (!AZ)"),
	$VBKREC(VBACKUP$_OPENOUT,	"OPENOUT, File: !AZ, errno: !SL - cannot be created as output (!AZ)"),
	$VBKREC(VBACKUP$_READERR,	"READERR, File: !AZ, errno: !SL - cannot be read (!AZ)"),
	$VBKREC(VBACKUP$_WRITERR,	"WRITERR, File: !AZ, errno: !SL - cannot be written (!AZ)"),
	$VBKREC(VBACKUP$_OPENDIR,	"OPENDIR, Directory: !AZ, errno: !SL - cannot be read (!AZ)"),
	$VBKREC(VBACKUP$_NOTSAVESET,	"NOTSAVESET, File: !AZ - is not a saveset"),
	$VBKREC(VBACKUP$_WRONGVOL,	"WRONGVOL, Volume: !UL, Saveset: !AZ - belongs to another saveset, ignored"),
	$VBKREC(VBACKUP$_MISSVOL,	"MISSVOL, Volume: !UL, Saveset: !AZ - is missing"),
	$VBKREC(VBACKUP$_NOTRAILER,	"NOTRAILER, Saveset: !AZ - has no trailer: the save did not complete, or its last volume is missing"),
	$VBKREC(VBACKUP$_BLKFIXED,	"BLKFIXED, Block: !UQ, Volume: !UL - was bad, rebuilt from its group"),
	$VBKREC(VBACKUP$_BLKLOST,	"BLKLOST, Block: !UQ, Volume: !UL - is bad and cannot be rebuilt"),
	$VBKREC(VBACKUP$_BADREC,	"BADREC, Block: !UQ, Volume: !UL - an invalid record, skipped"),
	$VBKREC(VBACKUP$_FILDAMAGED,	"FILDAMAGED, File: !AZ - is incomplete: its data was lost in bad blocks"),
	$VBKREC(VBACKUP$_CRCERR,	"CRCERR, File: !AZ - checksum mismatch: the data differ from what was saved"),
	$VBKREC(VBACKUP$_COMPARERR,	"COMPARERR, File: !AZ - !AZ"),
	$VBKREC(VBACKUP$_ATTRERR,	"ATTRERR, File: !AZ - !AZ not restored, errno: !SL (!AZ)"),
	$VBKREC(VBACKUP$_UNSUPP,	"UNSUPP, File: !AZ - !AZ not restored, errno: !SL (!AZ)"),
	$VBKREC(VBACKUP$_NOTFOUND,	"NOTFOUND, File: !AZ - is not in the saveset"),
	$VBKREC(VBACKUP$_NOFILES,	"NOFILES, Pattern: !AZ - no file matches it"),
	$VBKREC(VBACKUP$_TOODEEP,	"TOODEEP, Directory: !AZ, Levels: !UL - nested deeper, not descended"),
	$VBKREC(VBACKUP$_NOMEM,		"NOMEM, errno: !SL - cannot allocate memory (!AZ)"),
	$VBKREC(VBACKUP$_IVQUAL,	"IVQUAL, Value: !AZ, Qualifier: /!AZ - is not valid"),
	$VBKREC(VBACKUP$_IVTIME,	"IVTIME, Time: !AZ, Qualifier: /!AZ - is not a valid time"),
	$VBKREC(VBACKUP$_CONFQUAL,	"CONFQUAL, Qualifiers: /!AZ, /!AZ - cannot be given together"),
	$VBKREC(VBACKUP$_NOPARAM,	"NOPARAM, Parameter: !AZ - is missing"),
	$VBKREC(VBACKUP$_IVOP,		"IVOP, cannot tell what to do: !AZ"),
	$VBKREC(VBACKUP$_NOTOPIC,	"NOTOPIC, Topic: !AZ - sorry, no documentation on it"),
	$VBKREC(VBACKUP$_SAVESUMM,	"SAVESUMM, Files: !UQ, Bytes: !UQ, Blocks: !UQ, Volumes: !UL - saved"),
	$VBKREC(VBACKUP$_RESTSUMM,	"RESTSUMM, Files: !UQ, Bytes: !UQ - restored"),
	$VBKREC(VBACKUP$_CMPSUMM,	"CMPSUMM, Files: !UQ, Differences: !UQ - compared"),
	$VBKREC(VBACKUP$_FATALSAVE,	"FATALSAVE, Saveset: !AZ - could not be completed"),
	$VBKREC(VBACKUP$_VERIFYING,	"VERIFYING, Saveset: !AZ - verifying"),
	$VBKREC(VBACKUP$_NOCATALOG,	"NOCATALOG, Saveset: !AZ - has no catalog: it is listed by reading it whole"),
	$VBKREC(VBACKUP$_TOOMANY,	"TOOMANY, Too many: !AZ, Taken: !UL - the rest is ignored"),
	$VBKREC(VBACKUP$_RECORDED,	"RECORDED, Files: !UQ, Journal: !AZ - recorded"),
	$VBKREC(VBACKUP$_JNLERR,	"JNLERR, Journal: !AZ - !AZ, errno: !SL (!AZ)"),
	$VBKREC(VBACKUP$_NOJOURNAL,	"NOJOURNAL, Journal: !AZ - is not there yet: /SINCE=BACKUP saves everything"),
	$VBKREC(VBACKUP$_DELETED,	"DELETED, File: !AZ - deleted: it is not in the incremental saveset"),
	$VBKREC(VBACKUP$_MISSING,	"MISSING, File: !AZ - should be there from an earlier saveset, and is not"),
	$VBKREC(VBACKUP$_NOTINCR,	"NOTINCR, Saveset: !AZ - !AZ: nothing restored with /INCREMENTAL"),
	$VBKREC(VBACKUP$_COPIED,	"COPIED, File: !AZ - copied"),
	$VBKREC(VBACKUP$_CPYSUMM,	"CPYSUMM, Files: !UQ, Bytes: !UQ - copied"),
	$VBKREC(VBACKUP$_INCRSUMM,	"INCRSUMM, Files: !UQ - unchanged, listed as present, not saved"),
	$VBKREC(VBACKUP$_NOINODE,	"NOINODE, Saveset: !AZ, Files: !UL - not recorded: the catalog has no inode data (written before X01-02)"),
	$VBKREC(VBACKUP$_FILLOST,	"FILLOST, File: !AZ - not restored: its records were lost in bad blocks"),
	$VBKREC(VBACKUP$_UNNAMED,	"UNNAMED, Saveset: !AZ - blocks were lost and !AZ: files missing from the restore cannot all be named"),
	$VBKREC(VBACKUP$_PHYSMOUNTED,	"PHYSMOUNTED, Device: !AZ - is mounted!AZ on !AZ: !AZ"),
	$VBKREC(VBACKUP$_PHYSHELD,	"PHYSHELD, Device: !AZ - is in use (!AZ): free it first, or save what uses it"),
	$VBKREC(VBACKUP$_PHYSNOTDEV,	"PHYSNOTDEV, File: !AZ - is neither a block device nor a file"),
	$VBKREC(VBACKUP$_PHYSNOTPHYS,	"PHYSNOTPHYS, Saveset: !AZ - was not made with /PHYSICAL: restore it without /PHYSICAL"),
	$VBKREC(VBACKUP$_PHYSSMALL,	"PHYSSMALL, Device: !AZ, Bytes: !UQ, Saved: !UQ - too small, nothing written"),
	$VBKREC(VBACKUP$_PHYSLARGER,	"PHYSLARGER, Device: !AZ, Bytes: !UQ, Saved: !UQ - larger: the rest stays as it is, the file system keeps its old size"),
	$VBKREC(VBACKUP$_PHYSREPLACE,	"PHYSREPLACE, Device: !AZ - everything on it would be overwritten: give /REPLACE to do so"),
	$VBKREC(VBACKUP$_PHYSABORT,	"PHYSABORT, Device: !AZ - not overwritten: the answer was not YES"),
	$VBKREC(VBACKUP$_PHYSUUID,	"PHYSUUID, Device: !AZ - now carries the labels and UUIDs of the device saved: never mount it beside the original"),
	$VBKREC(VBACKUP$_PHYSSIZE,	"PHYSSIZE, Device: !AZ, Bytes: !UQ, then: !UQ - changed its size while it was read: the copy is not to be trusted"),
	$VBKREC(VBACKUP$_PHYSSUMM,	"PHYSSUMM, Device: !AZ, Bytes: !UQ, Data: !UQ - the rest zeros"),
	$VBKREC(VBACKUP$_IMGNOTVOL,	"IMGNOTVOL, File: !AZ - is neither the mount point of a file system nor a device: /IMAGE saves a whole volume"),
	$VBKREC(VBACKUP$_IMGNOTMNT,	"IMGNOTMNT, Device: !AZ - is not mounted: mount it (read-only is enough) and give the mount point or the device"),
	$VBKREC(VBACKUP$_IMGNOTIMG,	"IMGNOTIMG, Saveset: !AZ - was not made with /IMAGE: restore it without /IMAGE"),
	$VBKREC(VBACKUP$_IMGUNSUPP,	"IMGUNSUPP, Saveset: !AZ, Type: !AZ - VBACKUP does not make such a file system: use /PHYSICAL for it"),
	$VBKREC(VBACKUP$_IMGMKFS,	"IMGMKFS, Command: !AZ - failed: !AZ"),
	$VBKREC(VBACKUP$_IMGMOUNT,	"IMGMOUNT, Type: !AZ, Device: !AZ, errno: !UL - the new file system cannot be mounted (!AZ)"),
	$VBKREC(VBACKUP$_IMGSMALL,	"IMGSMALL, Device: !AZ, Bytes: !UQ, Needed: !UQ - too small, nothing written"),
	$VBKREC(VBACKUP$_IMGNOID,	"IMGNOID, Volume: !AZ - the !AZ of its file system is not known: the new one gets a new one"),
	$VBKREC(VBACKUP$_IMGCMD,	"IMGCMD, Command: !AZ"),
	$VBKREC(VBACKUP$_IMGSUMM,	"IMGSUMM, Device: !AZ, Type: !AZ, Files: !UQ, Bytes: !UQ - file system made, files restored"),
	$VBKREC(VBACKUP$_ORIGNOBASE,	"ORIGNOBASE, Saveset: !AZ - does not say where its files came from (made before X01-02): give an output directory"),
	$VBKREC(VBACKUP$_ORIGTARGET,	"ORIGTARGET, Saveset: !AZ, Target: !AZ - its files go back there"),
	$VBKREC(VBACKUP$_SRCDELETED,	"SRCDELETED, File: !AZ - deleted: it is in the saveset and verified"),
	$VBKREC(VBACKUP$_SRCKEPT,	"SRCKEPT, File: !AZ - not deleted: !AZ"),
	$VBKREC(VBACKUP$_DELSUMM,	"DELSUMM, Deleted: !UQ, Kept: !UQ"),
	$VBKREC(VBACKUP$_QUALUSE,	"QUALUSE, Qualifier: /!AZ - !AZ"),
	$VBKREC(VBACKUP$_MAXPARM,	"MAXPARM, Parameter: !AZ - one too many: only an input and an output are taken; a qualifier begins with /"),
	$VBKREC(VBACKUP$_NOKEY,		"NOKEY, Saveset: !AZ - needs a passphrase, and there is no terminal to ask it on: give /KEY_FILE=file or VBACKUP_KEY_FILE"),
	$VBKREC(VBACKUP$_WRONGKEY,	"WRONGKEY, Saveset: !AZ - the passphrase does not open it"),
	$VBKREC(VBACKUP$_KEYFILE,	"KEYFILE, Key file: !AZ - !AZ"),
	$VBKREC(VBACKUP$_KEYMATCH,	"KEYMATCH, the two passphrases differ: nothing saved"),
	$VBKREC(VBACKUP$_BLKFORGED,	"BLKFORGED, Block: !UQ, Volume: !UL - is not what was written: its CRC is right, its authentication fails"),
	$VBKREC(VBACKUP$_ENCRYPTED,	"ENCRYPTED, Saveset: !AZ, Iterations: !UL - encrypted: ChaCha20, HMAC-SHA256, PBKDF2"),
	$VBKREC(VBACKUP$_GLUED,		"GLUED, Parameter: !AZ - the qualifiers glued to it are taken as qualifiers"),
	$VBKREC(VBACKUP$_STARTED,	"STARTED, Operation: !AZ, Input: !AZ!AZ!AZ - started"),
	$VBKREC(VBACKUP$_COMPLETED,	"COMPLETED, Operation: !AZ, Seconds: !UL.!2ZL - !AZ"),
	$VBKREC(VBACKUP$_BLKCOPIED,	"BLKCOPIED, Block: !UQ, Volume: !UL - is bad, copied as it is: a restore repairs it from its group"),
	$VBKREC(VBACKUP$_XFRSUMM,	"XFRSUMM, Blocks: !UQ, Volumes: !UL, Bad: !UQ - copied"),
	$VBKREC(VBACKUP$_REMOTE,	"REMOTE, Node: !AZ, errno: !SL - the pipe to VBACKUP there cannot be made (!AZ)"),
	$VBKREC(VBACKUP$_REMOTEERR,	"REMOTEERR, Node: !AZ, Exit: !UL - VBACKUP there did not complete: see its messages above"),
	$VBKREC(VBACKUP$_VMSSAVESET,	"VMSSAVESET, Saveset: !AZ, Block size: !UL, Group size: !UL - an OpenVMS BACKUP saveset"),
	$VBKREC(VBACKUP$_VMSNOCRC,	"VMSNOCRC, Saveset: !AZ - written /NOCRC: its blocks carry no CRC, damage in them cannot be seen"),
	$VBKREC(VBACKUP$_VMSRAW,	"VMSRAW, File: !AZ, Organization: !AZ, Record format: !AZ - restored as it is on the VMS disk: its records are not converted"),
	$VBKREC(VBACKUP$_PARITYERR,	"PARITYERR, Block: !UQ, Volume: !UL - the group beginning here does not agree with its parity: a block of it with a right CRC holds other bytes, nothing of it is rebuilt"),
	$VBKREC(VBACKUP$_XATTRSKIP,	"XATTRSKIP, File: !AZ - an extended attribute not saved: it cannot be read, or is longer than 64 KB (on Windows: a stream)"),
	$VBKREC(VBACKUP$_ZCHECK,	"ZCHECK, Offset: !UQ - a record compressed did not decompress to the same octets: it is stored uncompressed (a fault of VBACKUP: report it)"),
	$VBKREC(VBACKUP$_NOTINSTREAM,	"NOTINSTREAM, File: !AZ - not restored: the catalog has it, the record stream does not, though no block was lost"),
	$VBKREC(VBACKUP$_BADNUM,	"BADNUM, Column: !UL - !AZ"),
	$VBKREC(VBACKUP$_CATCOUNT,	"CATCOUNT, Saveset: !AZ - its catalog holds !UQ entries, its trailer counts !UQ: the catalog is damaged or incomplete"),
	$VBKREC(VBACKUP$_CATPLACE,	"CATPLACE, File: !AZ - its record was not at the place its catalog entry gives: it was found by reading the whole record stream"),
	$VBKREC(VBACKUP$_NAMELOOKUP,	"NAMELOOKUP, !AZ: !AZ, errno: !SL - cannot be looked up (!AZ): !AZ"),
	$VBKREC(VBACKUP$_NOTREGULAR,	"NOTREGULAR, File: !AZ - !AZ: nothing extracted")
	};

static	EMSG_RECORD_DESC	s_msgdsc = {
	.msgnr		= (unsigned) $ARRSZ(s_msgtab),
	.facno		= VBACKUP$K_FACNO,
	.msgrec		= s_msgtab,
	.facname	= __FAC__
	};

static	int	s_errors, s_warnings;		/* Conditions E/F and W signalled so far	*/
static	int	s_confall;			/* /CONFIRM answered ALL			*/


int	vbk$inimsg	(void)
{
	__util$setlogfd(STDERR_FILENO);

	return	(int) __util$inimsg(&s_msgdsc);
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Note a condition that has just been signalled by $VBKMSG: E and F
**	are counted as errors, W as warnings.  The completion code of the
**	image is decided by the counts.
**
**  FORMAL PARAMETERS:
**
**	a_sts		The condition value
**
**  RETURN VALUE:
**	<a_sts>, unchanged, so that $VBKMSG still yields the condition.
**--
*/
int	vbk$note	(
		int		a_sts
			)
{
	switch ( $SEV(a_sts) )
		{
		case	STS$K_ERROR:
		case	STS$K_FATAL:
			s_errors++;
			break;

		case	STS$K_WARN:
			s_warnings++;
			break;
		}

	return	a_sts;
}

void	vbk$warned	(void)
{
	s_warnings++;
}

int	vbk$errors	(void)
{
	return	s_errors;
}

/*
**  The name of the standard input in a message: "(standard input)", or what
**  VBK$STDIN_NAMED made it - node::file, a saveset of another node read
**  through a pipe (VBKRSH.C).  NULL or "" - "(standard input)" again.
*/
static	const char *	s_stdinname = "(standard input)";

void	vbk$stdin_named	(
	const	char *		a_name
			)
{
	s_stdinname = (a_name && *a_name) ? a_name : "(standard input)";
}

/*
**  A saveset as a message names it: "-" is the standard input, named as
**  above; any other name as it is
*/
const char *	vbk$specname	(
	const	char *		a_spec
			)
{
	return	strcmp(a_spec, "-") ? a_spec : s_stdinname;
}

/*
**  A saveset that VBK$RD_OPEN did not open, said: by its
**  status - STS$K_WARN not a saveset (NOTSAVESET), STS$K_FATAL no memory
**  (NOMEM), any other that it cannot be read (OPENIN, with the errno).
**  Returns the condition signalled.
*/
int	vbk$openmsg	(
		int		a_status,
	const	char *		a_spec,
		int		a_err
			)
{
	if ( a_status == STS$K_WARN )
		return	$VBKMSG(VBACKUP$_NOTSAVESET, vbk$specname(a_spec));

	if ( a_status == STS$K_FATAL )
		return	$VBKMSG(VBACKUP$_NOMEM, ENOMEM, strerror(ENOMEM));

	return	$VBKMSG(VBACKUP$_OPENIN, vbk$specname(a_spec), a_err, strerror(a_err));
}

/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	The FAO of StarLet into a buffer, onto a stream, onto a descriptor:
**	the one way the utility makes a text ($VBKFAOB, $VBKFAOP, $VBKFAOD).
**
**  FORMAL PARAMETERS:
**
**	a_buf, a_size	The buffer and its size, the NUL included
**	a_ctl		The FAO control string
**	a_prmcnt	The number of parameters, each a fao_prm_t
**
**  RETURN VALUE:
**	vbk$faob: the length of the text, <a_size> when it was cut;
**	vbk$faop, vbk$faod: STS$K_SUCCESS, STS$K_ERROR - not written.
**--
*/
static	int	s_vbk$faol	(
		char *		a_buf,
		size_t		a_size,
	const	char *		a_ctl,
		int		a_prmcnt,
		va_list		a_ap
			)
{
fao_prm_t	l_prm [FAO$K_MAXPRM];
fao_desc_t	l_dsc;
unsigned short	l_len = 0;
int		l_status;

	if ( !a_size )
		return	0;

	a_prmcnt = (a_prmcnt > FAO$K_MAXPRM) ? FAO$K_MAXPRM : a_prmcnt;

	for ( int i = 0; i < a_prmcnt; i++ )
		l_prm [i] = va_arg(a_ap, fao_prm_t);

	l_dsc.dsc$w_length  = (unsigned short) (((a_size - 1) > 0xFFFF) ? 0xFFFF : (a_size - 1));
	l_dsc.dsc$b_dtype   = l_dsc.dsc$b_class = 0;
	l_dsc.dsc$a_pointer = a_buf;

	l_status = __util$faol(a_ctl, &l_len, &l_dsc, l_prm, a_prmcnt);

	a_buf [(l_len < a_size) ? l_len : (a_size - 1)] = '\0';

	return	(l_status == FAO$K_BUFOVF) ? (int) a_size : (int) l_len;
}

int	vbk$faob	(
		char *		a_buf,
		size_t		a_size,
	const	char *		a_ctl,
		int		a_prmcnt,
		...
			)
{
va_list	l_ap;
int	l_len;

	va_start(l_ap, a_prmcnt);
	l_len	= s_vbk$faol(a_buf, a_size, a_ctl, a_prmcnt, l_ap);
	va_end(l_ap);

	return	l_len;
}

int	vbk$faop	(
		FILE *		a_fp,
	const	char *		a_ctl,
		int		a_prmcnt,
		...
			)
{
char	l_buf [VBK$K_FAOBUF];
va_list	l_ap;
int	l_len;

	va_start(l_ap, a_prmcnt);
	l_len	= s_vbk$faol(l_buf, sizeof(l_buf), a_ctl, a_prmcnt, l_ap);
	va_end(l_ap);

	l_len	= (l_len >= (int) sizeof(l_buf)) ? (int) strlen(l_buf) : l_len;

	return	(fwrite(l_buf, 1, (size_t) l_len, a_fp) == (size_t) l_len) ? STS$K_SUCCESS : STS$K_ERROR;
}

int	vbk$faod	(
		int		a_fd,
	const	char *		a_ctl,
		int		a_prmcnt,
		...
			)
{
char	l_buf [VBK$K_FAOBUF];
va_list	l_ap;
int	l_len;

	va_start(l_ap, a_prmcnt);
	l_len	= s_vbk$faol(l_buf, sizeof(l_buf), a_ctl, a_prmcnt, l_ap);
	va_end(l_ap);

	l_len	= (l_len >= (int) sizeof(l_buf)) ? (int) strlen(l_buf) : l_len;

	return	(write(a_fd, l_buf, (size_t) l_len) == (ssize_t) l_len) ? STS$K_SUCCESS : STS$K_ERROR;
}

/*
**  The width of a number in a column of <a_w>: its digits when they are more
*/
uint32_t	vbk$numw	(
		uint32_t	a_w,
		uint64_t	a_v
			)
{
uint32_t	l_n = 1;

	while ( a_v >= 10 )
		{
		a_v	/= 10;
		l_n++;
		}

	return	(l_n > a_w) ? l_n : a_w;
}


int	vbk$warnings	(void)
{
	return	s_warnings;
}

int	vbk$exitcode	(void)
{
	return	s_errors ? VBACKUP$K_EXIT_ERROR : (s_warnings ? VBACKUP$K_EXIT_WARN : VBACKUP$K_EXIT_OK);
}


/*
**  Copy a string, cut to the buffer; STS$K_WARN - it has been cut
*/
int	vbk$strcpy	(
		size_t		a_bufsz,
		char *		a_buf,
	const	char *		a_src
			)
{
size_t	l_len = strnlen(a_src, a_bufsz);

	if ( !a_bufsz )
		return	STS$K_WARN;

	if ( l_len >= a_bufsz )
		{
		memcpy(a_buf, a_src, a_bufsz - 1);
		a_buf [a_bufsz - 1] = '\0';

		return	STS$K_WARN;
		}

	memcpy(a_buf, a_src, l_len + 1);

	return	STS$K_SUCCESS;
}

int	vbk$upcase	(
		size_t		a_len,
	const	char *		a_src,
		char *		a_dst
			)
{
	for ( size_t i = 0; i < a_len; i++ )
		a_dst [i] = (char) toupper((unsigned char) a_src [i]);

	a_dst [a_len] = '\0';

	return	STS$K_SUCCESS;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Convert a time string of /SINCE or /BEFORE into a binary time:
**	the keywords TODAY, YESTERDAY, TOMORROW, NOW - an unambiguous
**	abbreviation will do - and everything UTIL$BINTIM understands,
**	a delta being taken back from now.
**
**  FORMAL PARAMETERS:
**
**	a_str		The string, ASCIZ
**	a_time		Receives the binary time
**
**  RETURN VALUE:
**	STS$K_SUCCESS	- converted;
**	STS$K_ERROR	- the string cannot be converted.
**--
*/
int	vbk$cvttim	(
	const	char *		a_str,
		fao_time_t *	a_time
			)
{
static	const struct	vbk_kwtim_t
	{
	const char *	name;
	int		days;
	int		midnight;
	} l_kwtab [] = {
	{ "TODAY",	0,	1 },
	{ "YESTERDAY",	-1,	1 },
	{ "TOMORROW",	1,	1 },
	{ "NOW",	0,	0 }
	};

fao_time_t	l_now, l_tim = 0;
struct tm	l_tm = {0};
char		l_ups [VBACKUP$K_SZ_STR];
size_t		l_len;
time_t		l_t;

	if ( !a_str || !*a_str )
		return	STS$K_ERROR;

	l_len	= strnlen(a_str, sizeof(l_ups) - 1);
	vbk$upcase(l_len, a_str, l_ups);

	if ( !(1 & __util$gettim(&l_now)) )
		return	STS$K_ERROR;

	for ( int i = 0; i < (int) $ARRSZ(l_kwtab); i++ )
		{
		if ( strncmp(l_ups, l_kwtab[i].name, l_len) )
			continue;

		l_t	= (time_t) l_now;

		if ( !localtime_r(&l_t, &l_tm) )
			return	STS$K_ERROR;

		l_tm.tm_mday	+= l_kwtab[i].days;

		if ( l_kwtab[i].midnight )
			l_tm.tm_hour = l_tm.tm_min = l_tm.tm_sec = 0;

		l_tm.tm_isdst	= -1;

		if ( (l_t = mktime(&l_tm)) == (time_t) -1 )
			return	STS$K_ERROR;

		*a_time	= (fao_time_t) l_t;

		return	STS$K_SUCCESS;
		}

	if ( !(1 & __util$bintim(a_str, &l_tim)) )
		return	STS$K_ERROR;

	*a_time	= (l_tim < 0) ? (l_now + l_tim) : l_tim;

	return	STS$K_SUCCESS;
}


/*
**  Does a stored name match any of the patterns?  '*' takes any run, the
**  slash included, '%' and '?' one octet.  No patterns - no match.
*/
int	vbk$match	(
	const	char *		a_name,
		char * const *	a_pat,
		unsigned	a_npat
			)
{
	for ( unsigned i = 0; i < a_npat; i++ )
		if ( __util$pattern_match((char *) a_name, a_pat [i]) )
			return	STS$K_SUCCESS;

	return	STS$K_WARN;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Is there a terminal for /CONFIRM to ask at - the one VBK$CONFIRM
**	opens, /dev/tty?  Asked once at the start: without one every
**	question would be answered QUIT.
**
**  FORMAL PARAMETERS:
**
**	None.
**
**  RETURN VALUE:
**	STS$K_SUCCESS	- there is;
**	STS$K_ERROR	- there is not (errno says why).
**--
*/
int	vbk$tty_check	(void)
{
int	l_fd;

	if ( 0 > (l_fd = open("/dev/tty", O_RDWR | O_NOCTTY | O_CLOEXEC)) )
		return	STS$K_ERROR;

	close(l_fd);

	return	STS$K_SUCCESS;
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Ask about one file under /CONFIRM, at the terminal: YES, NO, QUIT
**	or ALL, as BACKUP asks; an empty answer is NO.
**
**  FORMAL PARAMETERS:
**
**	a_what		The action, "Save", "Restore", ...
**	a_name		The file
**
**  RETURN VALUE:
**	STS$K_SUCCESS	- go ahead (YES, or ALL now or before);
**	STS$K_WARN	- skip this one;
**	STS$K_FATAL	- stop (QUIT, or no terminal to ask at).
**--
*/
int	vbk$confirm	(
	const	char *		a_what,
	const	char *		a_name
			)
{
char	l_ans [32];
int	l_fd;
ssize_t	l_n;

	if ( s_confall )
		return	STS$K_SUCCESS;

	if ( 0 > (l_fd = open("/dev/tty", O_RDWR | O_CLOEXEC)) )
		return	STS$K_FATAL;

	for ( ;; )
		{
		$VBKFAOD(l_fd, "!AZ !AZ ? [N]: ", a_what, a_name);

		if ( 0 >= (l_n = read(l_fd, l_ans, sizeof(l_ans) - 1)) )
			{
			close(l_fd);

			return	STS$K_FATAL;
			}

		l_ans [l_n] = '\0';

		switch ( toupper((unsigned char) l_ans [0]) )
			{
			case	'Y':
				close(l_fd);
				return	STS$K_SUCCESS;

			case	'A':
				s_confall = 1;
				close(l_fd);
				return	STS$K_SUCCESS;

			case	'Q':
				close(l_fd);
				return	STS$K_FATAL;

			case	'N':
			case	'\n':
				close(l_fd);
				return	STS$K_WARN;
			}

		$VBKFAOD(l_fd, "  YES, NO, QUIT or ALL\n");
		}
}


/*
**  The event callback of the reader: the events become diagnostics.
**  The argument is the name of the saveset.
*/
void	vbk$rdevent	(
		void *		a_arg,
		int		a_ev,
		uint32_t	a_vol,
		uint64_t	a_blk
			)
{
const char *	l_spec = (const char *) a_arg;

	switch ( a_ev )
		{
		case	VBK$K_EV_REPAIRED:
			$VBKMSG(VBACKUP$_BLKFIXED, a_blk, a_vol);
			break;

		case	VBK$K_EV_LOST:
			$VBKMSG(VBACKUP$_BLKLOST, a_blk, a_vol);
			break;

		case	VBK$K_EV_MISSVOL:
			$VBKMSG(VBACKUP$_MISSVOL, a_vol, VBK$SPECNAME(l_spec));
			break;

		case	VBK$K_EV_WRONGVOL:
			$VBKMSG(VBACKUP$_WRONGVOL, a_vol, VBK$SPECNAME(l_spec));
			break;

		case	VBK$K_EV_BADREC:
			$VBKMSG(VBACKUP$_BADREC, a_blk, a_vol);
			break;

		case	VBK$K_EV_BADTAG:
			$VBKMSG(VBACKUP$_BLKFORGED, a_blk, a_vol);
			break;

		case	VBK$K_EV_PARITY:
			$VBKMSG(VBACKUP$_PARITYERR, a_blk, a_vol);
			break;
		}
}


/*
**++
**  FUNCTIONAL DESCRIPTION:
**
**	Join a stored name to a directory.  A stored name comes out of a
**	saveset, and a saveset is a file anybody may have made: a name
**	that is absolute, carries a NUL, or climbs with ".." is refused,
**	so that a restore never writes outside the directory it was given.
**
**  FORMAL PARAMETERS:
**
**	a_dir		The directory, "" - the current one
**	a_name		The stored name, not terminated
**	a_namelen	Its length
**	a_out		Receives the specification
**	a_outsz		Size of <a_out>
**
**  RETURN VALUE:
**	STS$K_SUCCESS	- <a_out> holds it;
**	STS$K_ERROR	- the name is refused, or too long.
**--
*/
int	vbk$mkpath	(
	const	char *		a_dir,
	const	char *		a_name,
		uint32_t	a_namelen,
		char *		a_out,
		size_t		a_outsz
			)
{
size_t	l_dirlen = strlen(a_dir);

	if ( !a_namelen || (a_name [0] == '/') || memchr(a_name, '\0', a_namelen) )
		return	STS$K_ERROR;

#ifdef	_WIN32
	if ( vbk$w_badname(a_name, a_namelen) )
		return	STS$K_ERROR;
#endif

	/* No component may be ".." */
	for ( uint32_t i = 0; i < a_namelen; )
		{
		uint32_t	j = i;

		while ( (j < a_namelen) && (a_name [j] != '/') )
			j++;

		if ( ((j - i) == 2) && (a_name [i] == '.') && (a_name [i + 1] == '.') )
			return	STS$K_ERROR;

		i	= j + 1;
		}

	while ( l_dirlen && (a_dir [l_dirlen - 1] == '/') && (l_dirlen > 1) )
		l_dirlen--;

	if ( (l_dirlen + 1 + a_namelen + 1) > a_outsz )
		return	STS$K_ERROR;

	if ( l_dirlen )
		{
		memcpy(a_out, a_dir, l_dirlen);

		if ( a_dir [l_dirlen - 1] != '/' )
			a_out [l_dirlen++] = '/';
		}

	memcpy(a_out + l_dirlen, a_name, a_namelen);
	a_out [l_dirlen + a_namelen] = '\0';

	return	STS$K_SUCCESS;
}
