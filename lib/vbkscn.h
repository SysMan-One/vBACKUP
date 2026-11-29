#ifndef	__VBKSCN$H__
#define	__VBKSCN$H__	1

#ifndef	__MODULE__
#define	__MODULE__	"VBKSCN"
#endif

#ifndef	__IDENT__
#define	__IDENT__	"X.01-26"
#endif

#ifndef	__REV__
#define	__REV__		"1.26.0"
#endif

/*
**++
**
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	vbkscn.h
**
**  ABSTRACT:	The texts the utility reads from outside - /VOLUME_SIZE and
**		/BY_OWNER, the numbers of the environment, the lines of
**		/proc/self/mountinfo and /proc/swaps - parsed by $SCAN_FAO of
**		StarLet 1.9.1: strict, every digit counted, every value range
**		checked, the whole text taken.
**
**  DESCRIPTION: Every routine returns a condition value of $SCAN_FAO
**		(STS$K_SUCCESS, FAO$K_*) and the offset where the scan
**		stopped, for the column of a message (offset + 1).  Only the
**		environment ones (VBK$SCN_ENV) log by themselves; the callers
**		of the others say what is wrong in their own words.
**
**		The utility links it (vbkcore, and vbackup.exe on Windows);
**		vbkx, vbkx.exe and the WCX plugin do not: they have no StarLet.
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

#ifdef	__cplusplus
extern "C" {
#endif

/*
**  The fields of one line of /proc/self/mountinfo (proc(5)):
**
**	36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 - ext3 /dev/root rw,errors=continue
**	(1)(2)(3)  (4)   (5)   (6)        (7)      (8)(9)  (10)      (11)
**
**  The sizes are those of the sscanf() the routine replaces: %4095s, %1023s, %63s.
*/
#define	VBK$K_MNTPATH	4096
#define	VBK$K_MNTOPTS	1024
#define	VBK$K_MNTTYPE	64

typedef struct vbk_mntline_t
{
	uint32_t	major, minor;			/* (3) the device of the file system		*/
	char		root [VBK$K_MNTPATH];		/* (4) only with VBK$K_MNT_FULL			*/
	char		point [VBK$K_MNTPATH];		/* (5) the mount point, escapes not undone	*/
	char		opts [VBK$K_MNTOPTS];		/* (6) the options of this mount		*/
	char		fstype [VBK$K_MNTTYPE];		/* (9) only with VBK$K_MNT_FULL			*/
	char		source [VBK$K_MNTPATH];		/* (10) only with VBK$K_MNT_FULL		*/
} VBK$MNTLINE;

enum	{
	VBK$K_MNT_HEAD = 0,				/* Fields 3, 5, 6: the root (4) is checked, not kept	*/
	VBK$K_MNT_FULL					/* Fields 3 to 6, and 9, 10 after the " - "		*/
};

int	vbk$scn_dec	(const char *a_str, size_t a_len, uint64_t a_max, uint64_t *a_val, size_t *a_pos);
int	vbk$scn_size	(const char *a_str, size_t a_len, uint64_t *a_size, size_t *a_pos);
int	vbk$scn_env	(const char *a_name, const char *a_val, int64_t a_lo, int64_t a_hi, int64_t *a_out);
int	vbk$scn_mountinfo (const char *a_line, size_t a_len, int a_what, VBK$MNTLINE *a_mnt, size_t *a_pos);
int	vbk$scn_mntline	(const char *a_line, size_t a_len, int a_cut, VBK$MNTLINE *a_mnt);
int	vbk$scn_mntstate (const char *a_line, size_t a_len, int a_cut, uint32_t a_major, uint32_t a_minor, char *a_where, size_t a_wsz);
int	vbk$scn_word	(const char *a_line, size_t a_len, char *a_word, size_t a_cap, size_t *a_pos);
const char *vbk$scn_why	(int a_sts);

#ifdef	__cplusplus
}
#endif

#endif	/* __VBKSCN$H__ */
