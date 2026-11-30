/*
**++
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	test/fault.c
**
**  ABSTRACT:	Fault injection for test/fault.sh, loaded by LD_PRELOAD:
**
**		- tmpfile(): the stream it gives - the catalog spool of a
**		  save, the only tmpfile() of the utility - is one of
**		  fopencookie() over the real temporary file, whose writes or
**		  reads fail with EIO once a number of octets has passed (a
**		  write: the first buffer that would go past them).  A write
**		  fails only when the buffer of the stream goes out: at an
**		  fwrite() that fills it, or at the flush - the one REWIND
**		  does and does not report.
**		- getpwuid_r(), getgrgid_r(), getpwnam_r(), getgrnam_r(): ERANGE
**		  for a buffer smaller than a size given, as for an entry
**		  larger than that (a group of many members);
**		- getpwnam_r(), getgrnam_r() - the lookups of a restore by
**		  name: an error given, as of an LDAP that cannot be reached
**		  (EIO), or ENOENT - "no such name" as some modules of NSS say it;
**		- getpwuid_r(), getgrgid_r() - the lookups of a save by id: the
**		  same.
**
**		Environment (nothing set - nothing changed):
**		  FAULT_SPOOL	- "w": the writes fail, "r": the reads fail;
**		  FAULT_AT	- the octets that pass before, 0 by default;
**		  FAULT_HIT	- a file: created when a failure was injected;
**		  FAULT_PWMIN	- the size a buffer of the lookups must have;
**		  FAULT_NAMERR	- the errno (a number) the lookups by name give;
**		  FAULT_IDERR	- the errno (a number) the lookups by id give.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  29-NOV-2026
**
**  MODIFICATION HISTORY:
**
**	X.01-26ECO02	29-NOV-2026	RRL
**		FAULT_IDERR: getpwuid_r, getgrgid_r fail with an errno given
**		(TheWorks todo of 29-NOV-2026: a save whose lookup fails with EIO).
**
**	X.01-26ECO01	29-NOV-2026	RRL
**		FAULT_NAMERR: getpwnam_r, getgrnam_r fail with an errno given
**		(TheWorks todo of 29-NOV-2026: small leftovers of 3c91f84).
**
**	X.01-26		29-NOV-2026	RRL
**		Initial version (TheWorks todos of 29-NOV-2026: a catalog spool
**		that fails its flush or its read; names larger than 4 KB).
**
**--
*/

#define	__MODULE__	"FAULT"
#define	__IDENT__	"X.01-26ECO02"
#define	__REV__		"1.26.2"

#ifndef	_GNU_SOURCE
#define	_GNU_SOURCE	1
#endif

#include	<dlfcn.h>
#include	<errno.h>
#include	<fcntl.h>
#include	<grp.h>
#include	<pwd.h>
#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<unistd.h>

typedef struct fault_cookie_t
{
	FILE *		real;			/* The temporary file itself			*/
	int		fd;
	int		wfail, rfail;		/* Which side fails				*/
	long long	left;			/* Octets that still pass			*/
} FAULT$COOKIE;


static	void	s_hit	(void)
{
const char *	l_hit = getenv("FAULT_HIT");
int		l_fd;

	if ( l_hit && (0 <= (l_fd = open(l_hit, O_WRONLY | O_CREAT | O_CLOEXEC, 0600))) )
		close(l_fd);
}

static	ssize_t	s_read	(void *a_c, char *a_buf, size_t a_n)
{
FAULT$COOKIE *	l_c = a_c;

	if ( l_c->rfail )
		{
		if ( l_c->left <= 0 )
			{
			s_hit();
			errno	= EIO;

			return	-1;
			}

		if ( (long long) a_n > l_c->left )
			a_n	= (size_t) l_c->left;
		}

	ssize_t	l_got = read(l_c->fd, a_buf, a_n);

	if ( l_c->rfail && (l_got > 0) )
		l_c->left -= l_got;

	return	l_got;
}

static	ssize_t	s_write	(void *a_c, const char *a_buf, size_t a_n)
{
FAULT$COOKIE *	l_c = a_c;

	/* A buffer that would go past the octets left fails whole: the stdio of glibc takes a short write for an error without errno */
	if ( l_c->wfail && ((long long) a_n > l_c->left) )
		{
		s_hit();
		errno	= EIO;

		return	-1;
		}

	ssize_t	l_put = write(l_c->fd, a_buf, a_n);

	if ( l_c->wfail && (l_put > 0) )
		l_c->left -= l_put;

	return	l_put;
}

static	int	s_seek	(void *a_c, off64_t *a_pos, int a_whence)
{
FAULT$COOKIE *	l_c = a_c;
off_t		l_pos = lseek(l_c->fd, (off_t) *a_pos, a_whence);

	if ( l_pos < 0 )
		return	-1;

	*a_pos	= l_pos;

	return	0;
}

static	int	s_close	(void *a_c)
{
FAULT$COOKIE *	l_c = a_c;
int		l_rc = fclose(l_c->real);

	free(l_c);

	return	l_rc;
}


FILE *	tmpfile	(void)
{
static	FILE *	(*l_next) (void);
const char *	l_mode = getenv("FAULT_SPOOL"), *l_at = getenv("FAULT_AT");
FAULT$COOKIE *	l_c;
FILE *		l_f;
cookie_io_functions_t l_io = { .read = s_read, .write = s_write, .seek = s_seek, .close = s_close };

	if ( !l_next && !(l_next = (FILE * (*) (void)) dlsym(RTLD_NEXT, "tmpfile")) )
		return	errno = ENOSYS, NULL;

	if ( !(l_f = l_next()) || !l_mode || !*l_mode )
		return	l_f;

	if ( !(l_c = calloc(1, sizeof(*l_c))) )
		return	fclose(l_f), errno = ENOMEM, NULL;

	l_c->real	= l_f;
	l_c->fd		= fileno(l_f);
	l_c->wfail	= (*l_mode == 'w');
	l_c->rfail	= (*l_mode == 'r');
	l_c->left	= l_at ? atoll(l_at) : 0;

	if ( !(l_f = fopencookie(l_c, "w+", l_io)) )
		return	fclose(l_c->real), free(l_c), errno = ENOMEM, NULL;

	return	l_f;
}


/*
**  The lookups: ERANGE below FAULT_PWMIN, else the C library's own
*/
static	int	s_small	(size_t a_len)
{
const char *	l_min = getenv("FAULT_PWMIN");

	if ( l_min && (a_len < (size_t) atoll(l_min)) )
		{
		s_hit();

		return	1;
		}

	return	0;
}

/*
**  The lookups by name: FAULT_NAMERR - the errno they give, 0 - none set
*/
static	int	s_namerr	(void)
{
const char *	l_err = getenv("FAULT_NAMERR");

	if ( l_err && atoi(l_err) )
		{
		s_hit();
		return	atoi(l_err);
		}

	return	0;
}

/*
**  The lookups by id: FAULT_IDERR - the errno they give, 0 - none set
*/
static	int	s_iderr	(void)
{
const char *	l_err = getenv("FAULT_IDERR");

	if ( l_err && atoi(l_err) )
		{
		s_hit();

		return	atoi(l_err);
		}

	return	0;
}

int	getpwuid_r	(uid_t a_uid, struct passwd *a_pw, char *a_buf, size_t a_len, struct passwd **a_res)
{
static	int	(*l_next) (uid_t, struct passwd *, char *, size_t, struct passwd **);
int		l_rc;

	*a_res	= NULL;

	if ( (l_rc = s_iderr()) )
		return	l_rc;

	if ( s_small(a_len) )
		return	ERANGE;

	if ( !l_next && !(l_next = (int (*) (uid_t, struct passwd *, char *, size_t, struct passwd **)) dlsym(RTLD_NEXT, "getpwuid_r")) )
		return	ENOSYS;

	return	l_next(a_uid, a_pw, a_buf, a_len, a_res);
}

int	getgrgid_r	(gid_t a_gid, struct group *a_gr, char *a_buf, size_t a_len, struct group **a_res)
{
static	int	(*l_next) (gid_t, struct group *, char *, size_t, struct group **);
int		l_rc;

	*a_res	= NULL;

	if ( (l_rc = s_iderr()) )
		return	l_rc;

	if ( s_small(a_len) )
		return	ERANGE;

	if ( !l_next && !(l_next = (int (*) (gid_t, struct group *, char *, size_t, struct group **)) dlsym(RTLD_NEXT, "getgrgid_r")) )
		return	ENOSYS;

	return	l_next(a_gid, a_gr, a_buf, a_len, a_res);
}

int	getpwnam_r	(const char *a_name, struct passwd *a_pw, char *a_buf, size_t a_len, struct passwd **a_res)
{
static	int	(*l_next) (const char *, struct passwd *, char *, size_t, struct passwd **);
int		l_rc;

	*a_res	= NULL;

	if ( (l_rc = s_namerr()) )
		return	l_rc;

	if ( s_small(a_len) )
		return	ERANGE;

	if ( !l_next && !(l_next = (int (*) (const char *, struct passwd *, char *, size_t, struct passwd **)) dlsym(RTLD_NEXT, "getpwnam_r")) )
		return	ENOSYS;

	return	l_next(a_name, a_pw, a_buf, a_len, a_res);
}

int	getgrnam_r	(const char *a_name, struct group *a_gr, char *a_buf, size_t a_len, struct group **a_res)
{
static	int	(*l_next) (const char *, struct group *, char *, size_t, struct group **);
int		l_rc;

	*a_res	= NULL;

	if ( (l_rc = s_namerr()) )
		return	l_rc;

	if ( s_small(a_len) )
		return	ERANGE;

	if ( !l_next && !(l_next = (int (*) (const char *, struct group *, char *, size_t, struct group **)) dlsym(RTLD_NEXT, "getgrnam_r")) )
		return	ENOSYS;

	return	l_next(a_name, a_gr, a_buf, a_len, a_res);
}
