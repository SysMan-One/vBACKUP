/*
**++
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	test/nomem.c
**
**  ABSTRACT:	Fault injection for test/nomem.sh: loaded into the utility by
**		LD_PRELOAD, it stands in front of the allocator that comes next
**		- the C library's, or that of AddressSanitizer in a sanitizer
**		build (dlsym RTLD_NEXT) - for malloc, calloc, realloc and the
**		aligned ones, and makes the N-th allocation of the process fail
**		with ENOMEM - that one alone, or that one and every later one.  The C library takes a
**		malloc of its own by design (the glibc manual, "Replacing
**		malloc"): its own allocations - stdio, scandir, tmpfile - are
**		counted and failed as well.
**
**		Environment (nothing set - nothing changed, only counted):
**		  NOMEM_AT	- N, from 1: the allocation to fail;
**		  NOMEM_FROM	- set (to anything): N and every one after it fail;
**		  NOMEM_COUNT	- a file: the number of allocations made, written
**				  at the exit;
**		  NOMEM_HIT	- a file: created when a failure was injected.
**
**		Under AddressSanitizer the shim must be let come first:
**		ASAN_OPTIONS=verify_asan_link_order=0 (nomem.sh sets it).  What
**		dlsym allocates while the next allocator is looked up comes
**		from a small static arena, never freed.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  29-NOV-2026
**
**  MODIFICATION HISTORY:
**
**	X.01-26		29-NOV-2026	RRL
**		Initial version: an out-of-memory on the save path must fail the
**		save (TheWorks todo of 29-NOV-2026).
**
**--
*/

#define	__MODULE__	"NOMEM"
#define	__IDENT__	"X.01-26"
#define	__REV__		"1.26.0"

#ifndef	_GNU_SOURCE
#define	_GNU_SOURCE	1
#endif

#include	<dlfcn.h>
#include	<errno.h>
#include	<fcntl.h>
#include	<stdatomic.h>
#include	<stdlib.h>
#include	<string.h>
#include	<unistd.h>

static	void *	(*s_malloc)	(size_t);
static	void *	(*s_calloc)	(size_t, size_t);
static	void *	(*s_realloc)	(void *, size_t);
static	void *	(*s_memalign)	(size_t, size_t);
static	void	(*s_free)	(void *);

static	atomic_ulong	s_count;
static	unsigned long	s_at;
static	int		s_from;
static	const char *	s_cntfile, *s_hitfile;

/* What dlsym wants while the next allocator is looked up: zeroes, given out once, never freed */
static	_Alignas(64) unsigned char	s_arena [65536];
static	size_t				s_arenaused;
static	int				s_looking;

static	void *	s_nomem$arena	(
		size_t		a_n
			)
{
void *	l_p;

	a_n	= (a_n + 63) & ~(size_t) 63;

	if ( a_n > (sizeof(s_arena) - s_arenaused) )
		return	NULL;

	l_p	= s_arena + s_arenaused;
	s_arenaused += a_n;

	return	l_p;
}

static	int	s_nomem$inarena	(
	const	void *		a_p
			)
{
	return	((const unsigned char *) a_p >= s_arena) && ((const unsigned char *) a_p < (s_arena + sizeof(s_arena)));
}

/*
**  The next allocator, looked up once: 0 - not to be had yet (inside dlsym)
*/
static	int	s_nomem$next	(void)
{
	if ( s_free )
		return	1;

	if ( s_looking )
		return	0;

	s_looking	= 1;
	s_malloc	= (void *(*)(size_t)) dlsym(RTLD_NEXT, "malloc");
	s_calloc	= (void *(*)(size_t, size_t)) dlsym(RTLD_NEXT, "calloc");
	s_realloc	= (void *(*)(void *, size_t)) dlsym(RTLD_NEXT, "realloc");
	s_memalign	= (void *(*)(size_t, size_t)) dlsym(RTLD_NEXT, "memalign");

	if ( s_malloc && s_calloc && s_realloc && s_memalign )
		s_free	= (void (*)(void *)) dlsym(RTLD_NEXT, "free");

	s_looking	= 0;

	return	s_free != NULL;
}

static	unsigned long	s_nomem$num	(
	const	char *		a_s
			)
{
unsigned long	l_v = 0;

	for ( ; a_s && (*a_s >= '0') && (*a_s <= '9'); a_s++ )
		l_v	= (l_v * 10) + (unsigned long) (*a_s - '0');

	return	l_v;
}

__attribute__((constructor))
static	void	s_nomem$init	(void)
{
	s_at		= s_nomem$num(getenv("NOMEM_AT"));
	s_from		= (getenv("NOMEM_FROM") != NULL);
	s_cntfile	= getenv("NOMEM_COUNT");
	s_hitfile	= getenv("NOMEM_HIT");
}

__attribute__((destructor))
static	void	s_nomem$fini	(void)
{
char		l_buf [32], *l_p = l_buf + sizeof(l_buf);
unsigned long	l_v = atomic_load(&s_count);
int		l_fd;

	if ( !s_cntfile || (0 > (l_fd = open(s_cntfile, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644))) )
		return;

	*--l_p	= '\n';

	do	*--l_p = (char) ('0' + (l_v % 10));
	while ( l_v /= 10 );

	(void) !write(l_fd, l_p, (size_t) (l_buf + sizeof(l_buf) - l_p));

	close(l_fd);
}

/*
**  Is this allocation to fail?  Counted either way
*/
static	int	s_nomem$fail	(void)
{
unsigned long	l_n = atomic_fetch_add(&s_count, 1) + 1;
int		l_fd;

	if ( !s_at || (s_from ? (l_n < s_at) : (l_n != s_at)) )
		return	0;

	if ( s_hitfile && (0 <= (l_fd = open(s_hitfile, O_WRONLY | O_CREAT | O_CLOEXEC, 0644))) )
		close(l_fd);

	errno	= ENOMEM;

	return	1;
}

void *	malloc		(size_t a_n)
{
	if ( !s_nomem$next() )
		return	s_nomem$arena(a_n);

	return	s_nomem$fail() ? NULL : s_malloc(a_n);
}

void *	calloc		(size_t a_n, size_t a_sz)
{
	if ( !s_nomem$next() )
		return	(a_sz && (a_n > ((size_t) -1 / a_sz))) ? NULL : s_nomem$arena(a_n * a_sz);

	return	s_nomem$fail() ? NULL : s_calloc(a_n, a_sz);
}

void	free		(void *a_p)
{
	if ( !a_p || s_nomem$inarena(a_p) || !s_nomem$next() )
		return;

	s_free(a_p);
}

void *	memalign	(size_t a_al, size_t a_n)
{
	if ( !s_nomem$next() )
		return	(a_al <= 64) ? s_nomem$arena(a_n) : NULL;

	return	s_nomem$fail() ? NULL : s_memalign(a_al, a_n);
}

void *	aligned_alloc	(size_t a_al, size_t a_n)	{ return memalign(a_al, a_n); }
void *	valloc		(size_t a_n)			{ return memalign((size_t) sysconf(_SC_PAGESIZE), a_n); }

void *	pvalloc		(size_t a_n)
{
size_t	l_pg = (size_t) sysconf(_SC_PAGESIZE);

	return	memalign(l_pg, (a_n + l_pg - 1) & ~(l_pg - 1));
}

/* A realloc that fails leaves the block as it was; realloc(p, 0) is a free, not an allocation */
void *	realloc		(void *a_p, size_t a_n)
{
	if ( a_p && s_nomem$inarena(a_p) )
		return	NULL;

	if ( !s_nomem$next() )
		return	a_p ? NULL : s_nomem$arena(a_n);

	if ( a_p && !a_n )
		return	s_realloc(a_p, 0);

	return	s_nomem$fail() ? NULL : s_realloc(a_p, a_n);
}

int	posix_memalign	(void **a_pp, size_t a_al, size_t a_n)
{
void *	l_p;

	if ( (a_al < sizeof(void *)) || (a_al & (a_al - 1)) )
		return	EINVAL;

	if ( !(l_p = memalign(a_al, a_n)) )
		return	ENOMEM;

	*a_pp	= l_p;

	return	0;
}
