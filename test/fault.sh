#!/bin/sh
#+++
#
#	FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
#
#	MODULE:		test/fault.sh
#
#	ABSTRACT:	Faults that must not give a saveset that passes for
#			complete, nor a reader that takes a short catalog for
#			the whole (TheWorks todos of 29-NOV-2026):
#			- the catalog spool of a save whose writes or reads
#			  fail (test/fault.c, by LD_PRELOAD) - at every few
#			  octets of it: the save fails (status 2, FATALSAVE, no
#			  TRAILER) or is whole;
#			- a saveset whose catalog lacks its last entry under a
#			  TRAILER that counts it (test/catcut.c): /LIST, the
#			  restore (a file, a pipe), /COMPARE, /INCREMENTAL,
#			  /EXTRACT, the journal rebuild and vbkx say CATCOUNT
#			  (or refuse), and whole savesets - plain, compressed
#			  (groups, the ring), encrypted, in volumes, full and
#			  incremental - say nothing;
#			- /CONFIRM without a terminal: refused, no saveset;
#			- a base that cannot be resolved (a directory removed
#			  under the save): the save fails;
#			- owner and group names whose entries do not fit 4 KB
#			  (ERANGE): saved all the same, and mapped back by them
#			  on a restore.
#
#	DESCRIPTION:	VBACKUP, VBKX name the images, FAULT the shim, CATCUT
#			the tool, SCRATCH a directory the script may fill and
#			remove.  KEEP=1 leaves the scratch directory.
#
#	AUTHOR:		StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
#
#	CREATION DATE:	29-NOV-2026
#
#	MODIFICATION HISTORY:
#
#		29-NOV-2026	RRL	X-01 : Initial version (TheWorks todos of 29-NOV-2026).
#
#---

VB=${VBACKUP:?"VBACKUP must name the image"}
VX=${VBKX:?"VBKX must name the extractor"}
SHIM=${FAULT:?"FAULT must name the shim"}
CUT=${CATCUT:?"CATCUT must name the tool"}
S=${SCRATCH:?"SCRATCH must name a scratch directory"}

TAPNAME=FAULT
. "$(dirname "$0")/tap.sh"

# AddressSanitizer: the shim comes first
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0"
export ASAN_OPTIONS

cleanup () { rm -rf "$S"; }
[ -n "$KEEP" ] || trap cleanup EXIT

cleanup
mkdir -p "$S" || exit 1
cd "$S" || exit 1

#	A tree whose spool is larger than the buffer of the stream: a write fails at an fwrite too, not only at the flush
#	The last entry of the catalog (the walk goes in the order of the names) is a regular file: src/d2/big
mkdir -p src/d0 src/d1 src/d2
head -c 700000 /dev/urandom > src/d0/bulk
for i in $(seq 1 300); do echo "file $i" > src/d1/file-with-a-longer-name-$i; done
head -c 70000 /dev/urandom > src/d2/big
ln -s d2/big src/a-link

$VB src good.bck > good.log 2>&1
check '[ $? = 0 ]' "the save without a fault: $(cat good.log)"
SPOOL=$(( $($VB good.bck /LIST /FORMAT=LS | wc -l) * 200 ))

#
#	1. The catalog spool: writes, then reads, failing from every few octets on
#
for MODE in w r; do
	l_bad="" l_hits=0

	for AT in 0 1 4 100 4095 4096 4100 8191 8192 9000 20000 40000 $SPOOL; do
		rm -f p.bck hit
		FAULT_SPOOL=$MODE FAULT_AT=$AT FAULT_HIT=hit LD_PRELOAD=$SHIM $VB src p.bck > p.log 2>&1
		l_rc=$?

		if [ ! -f hit ]; then
			# Not reached: the save is whole
			[ $l_rc = 0 ] && ! $VB p.bck /LIST 2>&1 | grep -q -E 'NOTRAILER|CATCOUNT' || l_bad="$l_bad $AT:unhit-rc$l_rc"
			continue
		fi

		l_hits=$((l_hits + 1))
		$VB p.bck /LIST > l.log 2>&1

		if [ $l_rc != 2 ] || ! grep -q 'catalog spool' p.log || ! grep -q FATALSAVE p.log || ! grep -q NOTRAILER l.log; then
			l_bad="$l_bad $AT:rc$l_rc($(grep -o -E -- '-[EF]-[A-Z]+' p.log | sort -u | tr '\n' ' '))"
		fi
	done

	check '[ $l_hits -gt 3 ] && [ -z "$l_bad" ]' "catalog spool /$MODE: $l_hits faults, wrong:$l_bad"
done

#	A spool smaller than the buffer of the stream: its only write is the flush before it is read - REWIND said nothing of it
mkdir -p small && echo one > small/f1 && echo two > small/f2
for MODE in w r; do
	rm -f p.bck hit
	FAULT_SPOOL=$MODE FAULT_HIT=hit LD_PRELOAD=$SHIM $VB small p.bck > p.log 2>&1
	l_rc=$?
	$VB p.bck /LIST > l.log 2>&1
	check '[ -f hit ] && [ $l_rc = 2 ] && grep -q "catalog spool" p.log && grep -q FATALSAVE p.log && grep -q NOTRAILER l.log' \
		"catalog spool /$MODE of a small tree: status $l_rc, $(grep -o -E -- '-[EF]-[A-Z]+' p.log | sort -u | tr '\n' ' ')"
done

#
#	2. A catalog short of its last entry, the TRAILER counting it
#
$CUT good.bck cut.bck > cut.log 2>&1
check '[ $? = 0 ] && [ -s cut.bck ]' "catcut: $(cat cut.log)"

# The entry left out: the last one of the catalog
LAST=$($VB good.bck /LIST /FORMAT=LS | tail -1 | sed 's/.* //')
check '[ -n "$LAST" ] && ! $VB cut.bck /LIST /FORMAT=LS 2>/dev/null | grep -q " $LAST\$"' "catcut: the last entry ($LAST) is still listed"

# The whole saveset says nothing of the kind
$VB good.bck /LIST > gl.log 2>&1
check '[ $? = 0 ] && ! grep -q CATCOUNT gl.log' "/LIST of the whole saveset: $(grep -- '-[EWF]-' gl.log)"

$VB cut.bck /LIST > cl.log 2>&1
check '[ $? = 2 ] && grep -q CATCOUNT cl.log' "/LIST of a short catalog: no CATCOUNT, $(grep -- '-[EWF]-' cl.log)"

rm -rf r1
$VB cut.bck r1 > r1.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q CATCOUNT r1.log && diff -r --no-dereference src r1/src > /dev/null' "restore of a short catalog: status $l_rc, $(grep -- '-[EWF]-' r1.log)"

rm -rf r2
cat cut.bck | $VB - r2 > r2.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q CATCOUNT r2.log && diff -r --no-dereference src r2/src > /dev/null' "restore of a short catalog from a pipe: status $l_rc, $(grep -- '-[EWF]-' r2.log)"

rm -rf r3
cat good.bck | $VB - r3 > r3.log 2>&1
check '[ $? = 0 ] && ! grep -q -E "CATCOUNT|NOTRAILER" r3.log' "restore of the whole saveset from a pipe: $(grep -- '-[EWF]-' r3.log)"

$VB cut.bck /COMPARE > c1.log 2>&1
l_rc=$?
check '[ $l_rc != 0 ] && grep -q CATCOUNT c1.log' "/COMPARE of a short catalog: status $l_rc, $(grep -- '-[EWF]-' c1.log)"

cat cut.bck | $VB - /COMPARE > c2.log 2>&1
l_rc=$?
check '[ $l_rc != 0 ] && grep -q CATCOUNT c2.log' "/COMPARE of a short catalog from a pipe: status $l_rc, $(grep -- '-[EWF]-' c2.log)"

$VB good.bck /COMPARE > c3.log 2>&1
check '[ $? = 0 ] && ! grep -q CATCOUNT c3.log' "/COMPARE of the whole saveset: $(grep -- '-[EWF]-' c3.log)"

# No false alarm on the other kinds of whole savesets: groups of small files, the ring, encrypted, volumes, PRESENT entries
printf 'a passphrase of the test\n' > key && chmod 600 key
rm -f ok.jnl
for KIND in "solid /DATA_FORMAT=COMPRESSED" "ring /DATA_FORMAT=COMPRESSED /NOSOLID" "crypt /ENCRYPT" "vols /VOLUME_SIZE=300K /BLOCK_SIZE=16384 /GROUP_SIZE=4" \
	"full /RECORD /JOURNAL=$S/ok.jnl" "incr /SINCE=BACKUP /JOURNAL=$S/ok.jnl"; do
	set -- $KIND
	l_k=$1
	shift
	rm -f k-$l_k.bck*
	VBACKUP_ZTHREADS=4 VBACKUP_KEY_FILE=$S/key VBACKUP_KDFITER=1000 $VB src k-$l_k.bck "$@" > k.log 2>&1
	l_rc=$?
	[ $l_k != vols ] || [ -s k-vols.bck.003 ] || l_rc="$l_rc(fewer than 3 volumes)"
	VBACKUP_KEY_FILE=$S/key $VB k-$l_k.bck /LIST > kl.log 2>&1
	l_lrc=$?
	VBACKUP_KEY_FILE=$S/key $VB k-$l_k.bck /COMPARE > kc.log 2>&1
	l_crc=$?
	l_prc=0
	rm -f kp.log
	[ $l_k = vols ] || { rm -rf kp; cat k-$l_k.bck | VBACKUP_KEY_FILE=$S/key $VB - kp > kp.log 2>&1; l_prc=$?; }
	check '[ $l_rc = 0 ] && [ $l_lrc = 0 ] && [ $l_crc = 0 ] && [ $l_prc = 0 ] && ! cat kl.log kc.log kp.log 2>/dev/null | grep -q CATCOUNT' \
		"no CATCOUNT on a whole saveset ($l_k): save $l_rc, list $l_lrc, compare $l_crc, pipe $l_prc, $(cat kl.log kc.log kp.log 2>/dev/null | grep -- '-[EWF]-' | head -3)"
done

# /INCREMENTAL would remove what the catalog lacks: refused, nothing touched
rm -rf inc && mkdir -p inc && cp -a src inc/ && echo stays > inc/src/stays
$VB cut.bck inc /INCREMENTAL > i1.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q CATCOUNT i1.log && grep -q NOTINCR i1.log && [ -f inc/src/stays ] && [ -e "inc/$LAST" ]' \
	"/INCREMENTAL of a short catalog: status $l_rc, $(grep -- '-[EWF]-' i1.log)"

# /EXTRACT of the entry the catalog lacks: found in the stream
case "$LAST" in
src/d2/big)
	$VB cut.bck /EXTRACT="$LAST" > x1.out 2> x1.log
	l_rc=$?
	check '[ $l_rc = 2 ] && grep -q CATCOUNT x1.log && cmp -s x1.out "$LAST"' "/EXTRACT of a name a short catalog lacks: status $l_rc, $(cat x1.log)"
	;;
*)	fail "the last entry is not src/d2/big: $LAST" ;;
esac

rm -f j.jnl
$VB cut.bck /RECORD /JOURNAL=$S/j.jnl > j1.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q CATCOUNT j1.log' "journal rebuild from a short catalog: status $l_rc, $(grep -- '-[EWF]-' j1.log)"

# vbkx: the listing reads the whole saveset, the status is not 0
$VX l cut.bck > v1.out 2> v1.log
l_rc=$?
check '[ $l_rc != 0 ] && grep -q "catalog holds" v1.log && grep -q "$LAST" v1.out' "vbkx l of a short catalog: status $l_rc, $(cat v1.log)"

$VX l good.bck > v2.out 2> v2.log
check '[ $? = 0 ] && ! grep -q "catalog holds" v2.log' "vbkx l of the whole saveset: $(cat v2.log)"

rm -rf v3 && mkdir v3
cat cut.bck | $VX x - -C v3 > v3.log 2>&1
l_rc=$?
check '[ $l_rc != 0 ] && grep -q "catalog holds" v3.log && diff -r --no-dereference src v3/src > /dev/null' "vbkx x of a short catalog from a pipe: status $l_rc, $(cat v3.log)"

rm -rf v4 && mkdir v4
$VX x cut.bck -C v4 "$LAST" > v4.log 2>&1
l_rc=$?
check '[ $l_rc != 0 ] && grep -q -E "catalog holds|damaged or incomplete" v4.log && ! grep -q "no such file" v4.log' "vbkx x by a name a short catalog lacks: status $l_rc, $(cat v4.log)"

#
#	3. /CONFIRM without a terminal: refused before anything is written
#
rm -f cf.bck
setsid -w $VB src cf.bck /CONFIRM < /dev/null > cf.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "QUALUSE.*CONFIRM" cf.log && [ ! -e cf.bck ]' "/CONFIRM without a terminal: status $l_rc, $(cat cf.log)"

#
#	4. A base that cannot be resolved: "." of a directory removed under the save
#
rm -f g.jnl && $VB small g0.bck /RECORD /JOURNAL=$S/g.jnl > g0.log 2>&1 && cp g.jnl g0.jnl
mkdir -p gone
( cd gone && rmdir ../gone && $VB . ../gone.bck /RECORD /JOURNAL=$S/g.jnl ) > gone.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q OPENIN gone.log && [ -s g0.jnl ] && cmp -s g.jnl g0.jnl' "a base not resolved: status $l_rc (the journal must stay as it was), $(cat gone.log)"

#
#	5. Names whose entries do not fit 4 KB: the buffer grows, they are saved
#
rm -f hit
FAULT_PWMIN=40000 FAULT_HIT=hit LD_PRELOAD=$SHIM $VB src pw.bck > pw.log 2>&1
l_rc=$?
OWN="$(id -un):$(id -gn)"
check '[ $l_rc = 0 ] && [ -f hit ] && $VB pw.bck /LIST /FULL | grep -q "Owner: $OWN "' \
	"names larger than 4 KB: status $l_rc, hit $([ -f hit ] && echo yes || echo no), $($VB pw.bck /LIST /FULL 2>&1 | grep -m1 Owner)"

# ... and looked up by them on a restore (getpwnam_r, getgrnam_r): /OWNER=ORIGINAL maps them back to this user
rm -rf pwr hit
FAULT_PWMIN=40000 FAULT_HIT=hit LD_PRELOAD=$SHIM $VB pw.bck pwr /OWNER=ORIGINAL > pwr.log 2>&1
l_rc=$?
check '[ $l_rc = 0 ] && [ -f hit ] && ! grep -q NOMEM pwr.log && [ "$(stat -c %U:%G pwr/src/d2/big)" = "$OWN" ]' "a restore by names larger than 4 KB: status $l_rc, $(grep -- '-[EWF]-' pwr.log | head -2)"

tap_end
