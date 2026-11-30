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
#			compression (/SOLID and /NOSOLID), a wildcard, an
#			encrypted one (its sealer threads), /RECORD (the journal
#			whole or not written) and /PHYSICAL of an image file.
#			And a saveset read: every N of /LIST, a restore,
#			/COMPARE and the journal rebuild (/RECORD of a saveset),
#			of a file and of a pipe, plain and encrypted, a restore
#			/INCREMENTAL, and a pipe of small groups whose TRAILER
#			comes inside a CATALOG record - the
#			opening of the saveset (VBK$RD_OPEN, the passphrase) and
#			the reading of it.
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
#			A saveset read, for every N at which a failure was
#			injected (PROBE_READ):
#			- completion code 0: the work is whole - the listing
#			  has every file, the restore gives the tree, the
#			  comparison finds no difference, the journal has
#			  every file - and no W, E or F message of VBACKUP;
#			- else: the code is 2, and NOMEM says why - or the
#			  command line was not parsed (CLI_RTNS, no message of
#			  VBACKUP); never a condition that would put it on the
#			  saveset (OPENIN, NOTSAVESET, NOTRAILER, NOCATALOG,
#			  BLKLOST, FILLOST, NOTINSTREAM, UNNAMED, CATCOUNT,
#			  COMPARERR, BADTAG, WRONGKEY), and a rebuild writes no
#			  journal (nor says RECORDED).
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
#		29-NOV-2026	RRL	X-03 : PROBE_READ: the opening and reading of a saveset -
#						/LIST, a restore, /COMPARE, the journal rebuild, of
#						a file and of a pipe, /INCREMENTAL, small groups
#						(TheWorks todo of 29-NOV-2026:
#						a memory failure at the open was OPENIN, NOTSAVESET
#						or NOTRAILER, and "RECORDED, Files: 0").
#
#		29-NOV-2026	RRL	X-02 : /RECORD and /PHYSICAL (an image file) probed too
#						(TheWorks todo of 29-NOV-2026).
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
# An image for /PHYSICAL: data, a run of zeros (left out of the saveset), data
{ head -c 300000 /dev/urandom; head -c 1048576 /dev/zero; head -c 200000 /dev/urandom; } > phys.img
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

#
#	/RECORD: as PROBE, and the journal - a fresh one each time - is
#	whole or not there.  A failure after the saveset was closed (said by
#	SAVESUMM: the journal short of an item - JNLERR - or of its buffer
#	when it is written - NOMEM) leaves a whole saveset and no journal.
#	$1 - the name, $2 - the mode.
#
probe_record () {
	l_name=$1 l_mode=$2

	rm -f cnt r.jnl
	NOMEM_COUNT=cnt LD_PRELOAD=$SHIM $VB src g.bck /REPLACE /RECORD /JOURNAL=$S/r.jnl > g.log 2>&1
	l_rc=$?
	l_nrec=$(sed -n 's/.*RECORDED, Files: \([0-9]*\),.*/\1/p' g.log)
	# What the journal says of the saveset: kind, files, bytes; and the files it holds
	l_sset=$($VB /JOURNAL=$S/r.jnl /LIST 2>/dev/null | awk '$3 == "full" { print $3, $4, $5, $6, $7 }')
	check '[ $l_rc = 0 ] && [ -n "$l_nrec" ] && [ -s r.jnl ] && [ -n "$l_sset" ]' "$l_name: the save without a failure: status $l_rc, $(grep -- '-[EF]-' g.log | head -2)"

	l_max=$(( $(cat cnt 2>/dev/null || echo 0) + 20 ))
	l_bad="" l_hits=0 l_fatal=0 l_jnl=0

	for N in $(seq 1 $l_max); do
		rm -rf p.bck hit out r.jnl r.jnl.tmp

		if [ $l_mode = from ]; then
			env NOMEM_AT=$N NOMEM_FROM=1 NOMEM_HIT=hit LD_PRELOAD=$SHIM $VB src p.bck /REPLACE /RECORD /JOURNAL=$S/r.jnl > p.log 2>&1
		else	env NOMEM_AT=$N NOMEM_HIT=hit LD_PRELOAD=$SHIM $VB src p.bck /REPLACE /RECORD /JOURNAL=$S/r.jnl > p.log 2>&1
		fi

		l_rc=$?
		[ -f hit ] || continue
		grep -q 'Sanitizer: CHECK failed' p.log && continue
		l_hits=$((l_hits + 1))

		if [ $l_rc = 0 ]; then
			# Done: the saveset whole, the journal with every file
			$VB p.bck /LIST > l.log 2>&1
			$VB /JOURNAL=$S/r.jnl /LIST > jl.log 2>&1
			if grep -q NOTRAILER l.log || ! grep -q "RECORDED, Files: $l_nrec," p.log || [ ! -s r.jnl ] \
				|| [ "$(awk -v s="$S/p.bck" '$3 == "full" && $8 == s { print $3, $4, $5, $6, $7 }' jl.log)" != "$l_sset" ] \
				|| ! grep -q "Total of 1 saveset, $l_nrec files recorded" jl.log \
				|| ! { $VB p.bck out > r.log 2>&1 && diff -r --no-dereference src out/src > /dev/null; }; then
				l_bad="$l_bad N=$N:success-but-incomplete"
			fi
		elif [ $l_rc != 2 ] || ! grep -q -E -- '-[EF][-:]' p.log; then
			l_bad="$l_bad N=$N:status-$l_rc-without-message"
		elif [ -e r.jnl ]; then
			l_bad="$l_bad N=$N:failed-but-journal-written"
		elif grep -q SAVESUMM p.log; then
			# The saveset closed (SAVESUMM), then the journal failed: not written, the saveset whole
			l_jnl=$((l_jnl + 1))
			$VB p.bck /LIST > l.log 2>&1
			grep -q NOTRAILER l.log && l_bad="$l_bad N=$N:journal-failed-saveset-incomplete"
		elif [ -e p.bck ]; then
			$VB p.bck /LIST > l.log 2>&1
			if ! grep -q NOTRAILER l.log || ! grep -q FATALSAVE p.log || ! grep -q -- '-F-NOMEM' p.log; then
				l_bad="$l_bad N=$N:failed-but-complete($(grep -o -E -- '-[EF]-[A-Z_]+' p.log | sort -u | tr '\n' ' '))"
			fi
			l_fatal=$((l_fatal + 1))
		fi
	done

	check '[ $l_hits -gt 0 ] && [ -z "$l_bad" ]' "$l_name /$l_mode: $l_hits failures injected, wrong:$(echo $l_bad | cut -c1-400)"
	echo "%VBACKUP-I-NOMEM, $l_name /$l_mode: $l_hits failures injected, $l_fatal savesets left incomplete, $l_jnl journals not written"
}

#
#	A saveset read, every N from 1 to a little past the allocations of a
#	good run: PROBE_READ <name> <mode> <op> <input>.  <op> - list,
#	restore, compare or rebuild; <input> - "file" (rd.bck by its name)
#	or "pipe" (rd.bck through the standard input).  The saveset is made
#	once (MKREAD), of a small tree: few allocations, a quick sweep.
#
read_run () {
	l_env=$1

	rm -rf rout r.jnl r.jnl.tmp

	case $l_op in
		list)	l_args="/LIST" ;;
		restore) l_args="rout" ;;
		increstore) l_args="rout /INCREMENTAL" ;;
		compare) l_args="/COMPARE" ;;
		rebuild) l_args="/RECORD /JOURNAL=$S/r.jnl" ;;
	esac

	if [ $l_in = pipe ]; then
		cat rd.bck | env $l_env LD_PRELOAD=$SHIM $VB - $l_args > rp.log 2>&1
	else	env $l_env LD_PRELOAD=$SHIM $VB rd.bck $l_args > rp.log 2>&1
	fi
}

# The work of a run that completed is whole: $1 - what the good run said of it (the listing's total, RECORDED)
read_whole () {
	case $l_op in
		list)	grep -q "$1" rp.log ;;
		restore|increstore) diff -r --no-dereference $l_tree rout/$l_tree > /dev/null ;;
		compare) grep -q "CMPSUMM, Files: $l_nfiles, Differences: 0" rp.log ;;
		rebuild) grep -q "$1" rp.log && [ -s r.jnl ] ;;
	esac
}

MISLEAD='-(OPENIN|NOTSAVESET|NOTRAILER|NOCATALOG|BLKLOST|FILLOST|NOTINSTREAM|UNNAMED|CATCOUNT|COMPARERR|BADTAG|WRONGKEY|RECORDED),'

probe_read () {
	l_name=$1 l_mode=$2 l_op=$3 l_in=$4

	rm -f cnt
	read_run "NOMEM_COUNT=$S/cnt"
	l_rc=$?
	case $l_op in
		list)	l_good=$(grep -o 'Total of [0-9]* files, [0-9]* bytes' rp.log) ;;
		rebuild) l_good=$(grep -o 'RECORDED, Files: [0-9]*,' rp.log) ;;
		*)	l_good=x ;;
	esac
	check '[ $l_rc = 0 ] && [ -n "$l_good" ] && read_whole "$l_good"' "$l_name: the run without a failure: status $l_rc, $(grep -- '-[EFW]-' rp.log | head -2)"

	l_max=$(( $(cat cnt 2>/dev/null || echo 0) + 20 ))
	l_bad="" l_hits=0 l_nomem=0

	for N in $(seq 1 $l_max); do
		rm -f hit

		if [ $l_mode = from ]; then
			read_run "NOMEM_AT=$N NOMEM_FROM=1 NOMEM_HIT=$S/hit"
		else	read_run "NOMEM_AT=$N NOMEM_HIT=$S/hit"
		fi

		l_rc=$?
		[ -f hit ] || continue
		grep -q 'Sanitizer: CHECK failed' rp.log && continue
		l_hits=$((l_hits + 1))

		if [ $l_rc = 0 ]; then
			if grep -q -E -- '%VBACKUP-[WEF]-' rp.log || ! read_whole "$l_good"; then
				l_bad="$l_bad N=$N:success-but-not-whole($(grep -o -E -- '-[WEF]-[A-Z_]+' rp.log | sort -u | tr '\n' ' '))"
			fi
		elif [ $l_rc != 2 ]; then
			l_bad="$l_bad N=$N:status-$l_rc"
		elif grep -q -E -- "$MISLEAD" rp.log; then
			l_bad="$l_bad N=$N:misleading($(grep -o -E -- "$MISLEAD" rp.log | sort -u | tr '\n' ' '))"
		elif [ $l_op = rebuild ] && [ -e r.jnl ]; then
			l_bad="$l_bad N=$N:failed-but-journal-written"
		elif grep -q -- '%VBACKUP-F-NOMEM,' rp.log; then
			l_nomem=$((l_nomem + 1))
		elif grep -q -E -- '%VBACKUP-' rp.log || ! grep -q -- '%CLI_RTNS-' rp.log; then
			# Not the command line before anything of VBACKUP: a failure not said for what it is
			l_bad="$l_bad N=$N:failed-without-NOMEM($(grep -o -E -- '-[WEF]-[A-Z_]+' rp.log | sort -u | tr '\n' ' '))"
		fi
	done

	check '[ $l_hits -gt 0 ] && [ $l_nomem -gt 0 ] && [ -z "$l_bad" ]' "$l_name /$l_mode: $l_hits failures injected, $l_nomem NOMEM, wrong:$(echo $l_bad | cut -c1-400)"
	echo "%VBACKUP-I-NOMEM, $l_name /$l_mode: $l_hits failures injected, $l_nomem said NOMEM"
}

# The saveset to read: a small tree (6 files), its twin encrypted; L_TREE and L_NFILES say which
mkread () {
	l_tree=rsrc l_nfiles=6
	mkdir -p rsrc/d
	for i in 1 2 3 4; do head -c $((i * 3000)) /dev/urandom > rsrc/d/f$i; done
	$VB rsrc rd.bck /REPLACE "$@" > mk.log 2>&1 || bail "the saveset to read is not made: $(cat mk.log)"
}

#
#	A saveset of small blocks and groups whose catalog spans them: the
#	TRAILER of a pipe comes in the group that ends a CATALOG record - its
#	failure is met in the middle of a record body (S_VBK$RAW)
#
mkgroups () {
	l_tree=gsrc l_nfiles=62
	mkdir -p gsrc/d
	for i in $(seq 1 60); do echo "file $i" > gsrc/d/a_rather_long_file_name_to_make_the_catalog_span_blocks_$i; done
	$VB gsrc rd.bck /REPLACE /BLOCK_SIZE=8192 /GROUP_SIZE=2 > mk.log 2>&1 || bail "the saveset of small groups is not made: $(cat mk.log)"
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
	probe_record record $M
	# /PHYSICAL of an image file: no device needed; restored plainly it is the file again
	probe physical $M phys.img 'cmp -s phys.img out/phys.img' /PHYSICAL
done

mkread
for M in once from; do
	for O in list restore compare rebuild; do
		for I in file pipe; do
			probe_read "read $O $I" $M $O $I
		done
	done
done
probe_read "read increstore file" once increstore file

# Small groups: the TRAILER of a pipe met inside a CATALOG record
mkgroups
for O in restore compare rebuild; do
	probe_read "read groups $O pipe" once $O pipe
done

# Encrypted: the passphrase opens the TRAILER and the SUMMARY of the stream (VBK$RD_SETKEY)
export VBACKUP_KEY_FILE=$S/key VBACKUP_KDFITER=1000
mkread /ENCRYPT
for O in list restore rebuild; do
	for I in file pipe; do
		probe_read "read encrypted $O $I" once $O $I
	done
done
unset VBACKUP_KEY_FILE VBACKUP_KDFITER

tap_end
