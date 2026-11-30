/*
**++
**
**  FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
**
**  MODULE:	prestress.c
**
**  ABSTRACT:	The stress test of the read-ahead (src/vbkpre.c): the walk
**		hands a directory over, passes files a worker is reading and
**		gives the directory back at once, round after round.
**
**  DESCRIPTION: Usage:  prestress [scratch-directory]
**
**		src/vbkpre.c is compiled into this test with its free()
**		turned into a quarantine: a block given back is filled with a
**		pattern and kept.  After the workers are joined the patterns
**		are checked - a block written after it was freed (a worker
**		writing to the file of a group VBK$PRE_POP had freed) is
**		found without a sanitizer (CTest runs it so).  Built by hand
**		with -fsanitize=address or thread it runs alike; PRESTRESS_FREE=1
**		frees at once, for the sanitizer to see the use after the free.  PRESTRESS_ROUNDS=n - the
**		rounds (default 4000).
**		Exit status 0 - no block was written after its free.
**
**  AUTHOR:	StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
**
**  CREATION DATE:  29-NOV-2026
**
**  MODIFICATION HISTORY:
**
**	X.01-26ECO01	29-NOV-2026	RRL
**		The directory checked for none and the paths of the files for a cut:
**		the build with -fsanitize and -Werror stopped on -Wformat-truncation
**		(TheWorks todo of 29-NOV-2026).
**
**	X.01-26		29-NOV-2026	RRL
**		Initial version (TheWorks 48-102).
**
**--
*/

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<malloc.h>
#include	<pthread.h>
#include	<sched.h>

/* The quarantine: the free() of src/vbkpre.c, and of nothing else */
static	void	s_pst$qfree	(void *a_p);

#define	free(a)		s_pst$qfree(a)
#include	"../src/vbkpre.c"
#undef	free

#undef	__MODULE__
#undef	__IDENT__
#undef	__REV__
#define	__MODULE__	"PRESTRESS"
#define	__IDENT__	"X.01-26ECO01"
#define	__REV__		"1.26.1"

#define	PST$K_FILES	48			/* Files of the directory			*/
#define	PST$K_FILESZ	(192 * 1024)		/* ... octets each				*/
#define	PST$K_BATCH	250			/* Rounds between two checks			*/
#define	PST$K_PATTERN	0xA5

typedef struct pst_q_t
{
	void *		p;
	size_t		len;
} PST$Q;

static	pthread_mutex_t	s_qmtx = PTHREAD_MUTEX_INITIALIZER;
static	PST$Q *		s_q;
static	size_t		s_nq, s_qcap;
static	unsigned long	s_bad;
static	int		s_real;			/* PRESTRESS_FREE=1: freed at once, for ASan	*/

static	void	s_pst$qfree	(void *a_p)
{
size_t	l_len;

	if ( !a_p )
		return;

	if ( s_real )
		{
		free(a_p);
		return;
		}

	l_len	= malloc_usable_size(a_p);
	memset(a_p, PST$K_PATTERN, l_len);

	pthread_mutex_lock(&s_qmtx);

	if ( (s_nq == s_qcap) )
		{
		size_t	l_cap = s_qcap ? 2 * s_qcap : 4096;
		PST$Q *	l_n = realloc(s_q, l_cap * sizeof(PST$Q));

		if ( !l_n )
			{
			pthread_mutex_unlock(&s_qmtx);
			abort();
			}

		s_q	= l_n;
		s_qcap	= l_cap;
		}

	s_q [s_nq].p	= a_p;
	s_q [s_nq++].len = l_len;

	pthread_mutex_unlock(&s_qmtx);
}

/* No thread of the read-ahead is left: every block of the quarantine checked and freed */
static	void	s_pst$qcheck	(void)
{
	for ( size_t i = 0; i < s_nq; i++ )
		{
		const unsigned char *	l_b = s_q [i].p;

		for ( size_t j = 0; j < s_q [i].len; j++ )
			if ( l_b [j] != PST$K_PATTERN )
				{
				if ( ++s_bad <= 5 )
					printf("  FAIL: a block of %zu octets written after its free (octet %zu is 0x%02X)\n",
						s_q [i].len, j, l_b [j]);

				break;
				}

		free(s_q [i].p);
		}

	s_nq	= 0;
}

/* The pages of the files out of the cache: the workers read from the device */
static	void	s_pst$cold	(char a_paths [][512], int a_n)
{
	for ( int i = 0; i < a_n; i++ )
		{
		int	l_fd = open(a_paths [i], O_RDONLY);

		if ( l_fd >= 0 )
			{
			posix_fadvise(l_fd, 0, 0, POSIX_FADV_DONTNEED);
			close(l_fd);
			}
		}
}

int	main	(int argc, char **argv)
{
static	VBK$OPTS	l_opts;
static	char		l_paths [PST$K_FILES][512];
static	uint8_t		l_data [PST$K_FILESZ];
const	char *		l_dir = (argc > 1) ? argv [1] : "prestress.d";
const	char *		l_names [PST$K_FILES];
const	char *		l_env = getenv("PRESTRESS_ROUNDS");
long			l_rounds = l_env ? atol(l_env) : 4000;
unsigned		l_seed = 48102;
unsigned long		l_takes = 0;

	setvbuf(stdout, NULL, _IONBF, 0);
	s_real	= getenv("PRESTRESS_FREE") && (*getenv("PRESTRESS_FREE") == '1');

	if ( !l_dir || !*l_dir || (strlen(l_dir) > (sizeof(l_paths [0]) - sizeof("/f00"))) )
		{
		printf("  FAIL: the directory is none, or too long for the paths of its files\n");
		return	1;
		}

	/* With all its parents: VBACKUP_TESTDIR may not be there yet (ctest -R prestress, ctest -j) */
	for ( size_t i = 1, l_n = strlen(l_dir); i <= l_n; i++ )
		if ( (l_dir [i] == '/') || !l_dir [i] )
			{
			char	l_part [512];

			if ( i >= sizeof(l_part) )
				break;

			memcpy(l_part, l_dir, i);
			l_part [i] = '\0';
			mkdir(l_part, 0700);
			}

	if ( mkdir(l_dir, 0700) && (errno != EEXIST) )
		{
		printf("  FAIL: mkdir %s: %s\n", l_dir, strerror(errno));
		return	1;
		}

	memset(l_data, 'v', sizeof(l_data));

	for ( int i = 0; i < PST$K_FILES; i++ )
		{
		/* Sizes from a page to the whole: some workers are through at once, some read long */
		size_t	l_sz = (size_t) 4096 * (size_t) (1 + i);
		int	l_fd;

		if ( (size_t) snprintf(l_paths [i], sizeof(l_paths [i]), "%s/f%02d", l_dir, i) >= sizeof(l_paths [i]) )
			{
			printf("  FAIL: the path of file %d does not fit\n", i);
			return	1;
			}
		l_names [i] = l_paths [i] + strlen(l_dir) + 1;

		if ( (0 > (l_fd = open(l_paths [i], O_WRONLY | O_CREAT | O_TRUNC, 0600)))
			|| ((ssize_t) l_sz != write(l_fd, l_data, l_sz)) )
			{
			printf("  FAIL: %s: %s\n", l_paths [i], strerror(errno));
			return	1;
			}

		close(l_fd);
		}

	setenv("VBACKUP_PREFETCH", "16", 1);

	for ( long r = 0; r < l_rounds; )
		{
		s_pst$cold(l_paths, PST$K_FILES);
		vbk$pre_start(&l_opts);

		if ( !l_opts.pre )
			{
			printf("  FAIL: no read-ahead started\n");
			return	1;
			}

		for ( long b = 0; (b < PST$K_BATCH) && (r < l_rounds); b++, r++ )
			{
			int	l_k = (int) (rand_r(&l_seed) % PST$K_FILES);
			int	l_spin = (int) (rand_r(&l_seed) % 64);

			vbk$pre_push(l_opts.pre, l_dir, l_names, PST$K_FILES);

			/* Let the workers start on some of them */
			for ( int s = 0; s < l_spin; s++ )
				sched_yield();

			/* The walk takes one file - those before it, some BUSY, are passed - then leaves the directory */
			vbk$pre_take(l_opts.pre, l_paths [l_k]);
			l_takes++;

			if ( rand_r(&l_seed) & 1 )
				{
				/* A directory inside it: pushed and gone while the workers still read the parent */
				vbk$pre_push(l_opts.pre, l_dir, l_names + l_k, (uint32_t) (PST$K_FILES - l_k));
				vbk$pre_pop(l_opts.pre);
				}

			vbk$pre_pop(l_opts.pre);
			}

		vbk$pre_stop(&l_opts);
		s_pst$qcheck();
		}

	for ( int i = 0; i < PST$K_FILES; i++ )
		unlink(l_paths [i]);

	rmdir(l_dir);

	printf("PRESTRESS: %ld rounds, %lu takes, %lu blocks written after their free\n", l_rounds, l_takes, s_bad);

	free(s_q);

	return	s_bad ? 1 : 0;
}
