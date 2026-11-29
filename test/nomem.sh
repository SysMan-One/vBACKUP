#!/bin/sh
#+++
#
#	FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
#
#	MODULE:		test/nomem.sh
#
#	ABSTRACT:	A save that runs out of memory must fail: the N-th
#			allocation of the process made to fail (test/nomem.c,
#			by LD_PRELOAD) for every N of a save, that one alone and
#			that one with every later one, over a plain save, a
#			compressed one by the save itself and by the ring of the
#			compression (/SOLID and /NOSOLID), a wildcard, and an
#			encrypted one (its sealer threads).
#
#	DESCRIPTION:	For every N at which a failure was injected:
#			- completion code 0: the saveset is complete (no
#			  NOTRAILER from /LIST) and restores to the tree as it is;
#			- else: the code is 2, an E or F message says why, and a
#			  saveset left behind is incomplete - /LIST says
#			  NOTRAILER, the save said NOMEM and FATALSAVE.
#			A saveset that looks complete after a failed save is
#			the fault this test is for: a later restore would take
#			it for the whole tree.
#
#			VBACKUP names the image, NOMEM the shim, SCRATCH a
#			directory the script may fill and remove.  In a build
#			with AddressSanitizer the shim stands in front of its
#			allocator, so a leak or a use after free on a path of
#			failure fails the test too (its status is not 0 or 2).
#			A run whose failure hit the runtime of the sanitizer
#			itself ("CHECK failed": a thread it could not set up) is
#			not counted.
#			KEEP=1 leaves the scratch directory for a look.
#
#	AUTHOR:		StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
#
#	CREATION DATE:	29-NOV-2026
#
#	MODIFICATION HISTORY:
#
#		29-NOV-2026	RRL	X-01 : Initial version (TheWorks todo of 29-NOV-2026:
#						an out-of-memory in the walk must fail the save).
#
#---

VB=${VBACKUP:?"VBACKUP must name the image"}
SHIM=${NOMEM:?"NOMEM must name the shim"}
S=${SCRATCH:?"SCRATCH must name a scratch directory"}

TAPNAME=NOMEM
. "$(dirname "$0")/tap.sh"

# AddressSanitizer: the shim comes first, in front of its allocator
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0"
export ASAN_OPTIONS

cleanup () { rm -rf "$S"; }
[ -n "$KEEP" ] || trap cleanup EXIT

cleanup
mkdir -p "$S" || exit 1
cd "$S" || exit 1

mkdir -p src/d1 src/d2
for i in $(seq 1 20); do head -c $((i * 1500)) /dev/urandom > src/d1/f$i; done
yes hello | head -c 300000 > src/d2/big
ln src/d1/f1 src/d2/hl
ln -s f2 src/d1/sl
printf 'a passphrase of the test\n' > key
chmod 600 key

# The shim must be in front: a save under it counts its allocations
rm -f cnt
NOMEM_COUNT=cnt LD_PRELOAD=$SHIM $VB src x.bck > x.log 2>&1
[ $? = 0 ] && [ -s cnt ] && [ "$(cat cnt)" -gt 50 ] || bail "the shim counts no allocations: $(cat cnt 2>/dev/null) $(cat x.log)"

#
#	One configuration, one mode: every N from 1 to a little past the
#	allocations of a good save.  $1 - the name, $2 - "from" or "once",
#	$3 - the input, $4 - the check of a restored tree, the rest - the
#	qualifiers of the save.
#
probe () {
	l_name=$1 l_mode=$2 l_in=$3 l_same=$4
	shift 4

	rm -f cnt
	NOMEM_COUNT=cnt LD_PRELOAD=$SHIM $VB $l_in g.bck /REPLACE "$@" > g.log 2>&1
	l_rc=$?
	check '[ $l_rc = 0 ]' "$l_name: the save without a failure: status $l_rc, $(grep -- '-[EF]-' g.log | head -2)"

	# The threads (compression, read-ahead, writer) do not allocate in the same order every time: a margin past the end
	l_max=$(( $(cat cnt 2>/dev/null || echo 0) + 20 ))

	l_bad="" l_hits=0 l_fatal=0

	for N in $(seq 1 $l_max); do
		rm -rf p.bck hit out

		if [ $l_mode = from ]; then
			env NOMEM_AT=$N NOMEM_FROM=1 NOMEM_HIT=hit LD_PRELOAD=$SHIM $VB $l_in p.bck /REPLACE "$@" > p.log 2>&1
		else	env NOMEM_AT=$N NOMEM_HIT=hit LD_PRELOAD=$SHIM $VB $l_in p.bck /REPLACE "$@" > p.log 2>&1
		fi

		l_rc=$?
		[ -f hit ] || continue

		# The runtime of the sanitizer itself without memory (a thread it starts): not the save's doing
		grep -q 'Sanitizer: CHECK failed' p.log && continue
		l_hits=$((l_hits + 1))

		if [ $l_rc = 0 ]; then
			# Done all the same: then it is whole
			$VB p.bck /LIST > l.log 2>&1
			if grep -q NOTRAILER l.log || ! { $VB p.bck out > r.log 2>&1 && eval "$l_same"; }; then
				l_bad="$l_bad N=$N:success-but-incomplete"
			fi
		elif [ $l_rc != 2 ] || ! grep -q -E -- '-[EF][-:]' p.log; then
			l_bad="$l_bad N=$N:status-$l_rc-without-message"
		elif [ -e p.bck ]; then
			# Failed with a saveset left: it must not pass for complete
			$VB p.bck /LIST > l.log 2>&1
			if ! grep -q NOTRAILER l.log || ! grep -q FATALSAVE p.log || ! grep -q -- '-F-NOMEM' p.log; then
				l_bad="$l_bad N=$N:failed-but-complete($(grep -o -E -- '-[EF]-[A-Z_]+' p.log | sort -u | tr '\n' ' '))"
			fi
			l_fatal=$((l_fatal + 1))
		fi
	done

	check '[ $l_hits -gt 0 ] && [ -z "$l_bad" ]' "$l_name /$l_mode: $l_hits failures injected, wrong:$(echo $l_bad | cut -c1-400)"
	echo "%VBACKUP-I-NOMEM, $l_name /$l_mode: $l_hits failures injected, $l_fatal savesets left incomplete"
}

SAME='diff -r --no-dereference src out/src > /dev/null'
WILD='[ "$(ls out/d1 | wc -l)" = 11 ] && cmp -s src/d1/f10 out/d1/f10 && cmp -s src/d1/f19 out/d1/f19'

for M in once from; do
	probe plain $M src "$SAME"
	export VBACKUP_ZTHREADS=1
	probe compressed $M src "$SAME" /DATA_FORMAT=COMPRESSED
	export VBACKUP_ZTHREADS=4
	probe ring $M src "$SAME" /DATA_FORMAT=COMPRESSED
	probe ring-nosolid $M src "$SAME" /DATA_FORMAT=COMPRESSED /NOSOLID
	# LZMA: its check decompresses into memory of its own (lib/vbklz4.c)
	[ $M = once ] && probe ring-lzma $M src "$SAME" /DATA_FORMAT=COMPRESSED /LEVEL=7
	unset VBACKUP_ZTHREADS
	probe wildcard $M "src/.../f1*" "$WILD"
	# The key for the save, the listing and the restore alike; few iterations - a run is to be quick
	export VBACKUP_KEY_FILE=$S/key VBACKUP_KDFITER=1000
	probe encrypted $M src "$SAME" /ENCRYPT
	unset VBACKUP_KEY_FILE VBACKUP_KDFITER
done

tap_end
