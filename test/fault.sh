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
#			  on a restore;
#			- (small leftovers of 3c91f84) CATCOUNT from a pipe names
#			  "(standard input)", in vbkx too; /EXTRACT of a catalog entry whose
#			  place does not hold its file (test/catcut.c -far,
#			  -other) searches the stream (CATPLACE), one the stream
#			  lacks (-name) is NOTINSTREAM, never NOTFOUND, one PRESENT
#			  NOTFOUND; a file in a missing volume or in bad blocks is
#			  FILLOST, each bad block said once; a file cut short is
#			  FILDAMAGED; a restore whose lookups by name fail (EIO)
#			  says it once for each name and completes with a warning
#			  (run as a user other than root, the ids are the user's
#			  own either way), ENOENT says nothing;
#			- (TheWorks todos of 29-NOV-2026) a saveset of another
#			  node (node::file, through a stand-in for ssh) is named
#			  node::file in CATCOUNT, not "(standard input)"; a pipe is
#			  "(standard input)" in NOTSAVESET, MISSVOL, WRONGKEY; the
#			  journal rebuild from a pipe records its files (one cut
#			  short: NOTRAILER, nothing); a save whose lookups by id
#			  fail (EIO) says NAMELOOKUP once for each id; /EXTRACT of
#			  a directory is NOTREGULAR alone (status 2); a catalog
#			  place in the first SOLID of a chain, the file in a later
#			  one (test/catcut.c -chain): CATPLACE.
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
#		29-NOV-2026	RRL	X-02 : CATCOUNT of a pipe, /EXTRACT of an entry misplaced, NAMELOOKUP
#						(TheWorks todo of 29-NOV-2026: small leftovers of 3c91f84).
#		29-NOV-2026	RRL	X-03 : node::file in CATCOUNT, a pipe in NOTSAVESET, MISSVOL, WRONGKEY,
#						the journal rebuild from a pipe, NAMELOOKUP of a save, NOTREGULAR,
#						CATPLACE in a SOLID chain (TheWorks todos of 29-NOV-2026).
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
check 'grep -q "CATCOUNT, Saveset: (standard input) - " r2.log && ! grep -q "Saveset: - " r2.log' "a pipe named in CATCOUNT: $(grep CATCOUNT r2.log)"

rm -rf r3
cat good.bck | $VB - r3 > r3.log 2>&1
check '[ $? = 0 ] && ! grep -q -E "CATCOUNT|NOTRAILER" r3.log' "restore of the whole saveset from a pipe: $(grep -- '-[EWF]-' r3.log)"

$VB cut.bck /COMPARE > c1.log 2>&1
l_rc=$?
check '[ $l_rc != 0 ] && grep -q CATCOUNT c1.log' "/COMPARE of a short catalog: status $l_rc, $(grep -- '-[EWF]-' c1.log)"

cat cut.bck | $VB - /COMPARE > c2.log 2>&1
l_rc=$?
check '[ $l_rc != 0 ] && grep -q CATCOUNT c2.log' "/COMPARE of a short catalog from a pipe: status $l_rc, $(grep -- '-[EWF]-' c2.log)"
check 'grep -q "CATCOUNT, Saveset: (standard input) - " c2.log && ! grep -q "Saveset: - " c2.log' "a pipe named in CATCOUNT of /COMPARE: $(grep CATCOUNT c2.log)"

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

# /EXTRACT of an entry the catalog has whose place does not hold its file: the stream is searched, never NOTFOUND
for MODE in far other name; do
	$CUT -$MODE good.bck m-$MODE.bck > mc.log 2>&1
	l_rc=$?
	check '[ $l_rc = 0 ] && [ -s m-$MODE.bck ]' "catcut -$MODE: $(cat mc.log)"
done

$VB good.bck /EXTRACT="$LAST" > x0.out 2> x0.log
l_rc=$?
check '[ $l_rc = 0 ] && cmp -s x0.out "$LAST" && ! grep -q -E "CATPLACE|NOTFOUND" x0.log' "/EXTRACT from a whole catalog: $(grep -- '-[EWF]-' x0.log)"

for MODE in far other; do
	$VB m-$MODE.bck /EXTRACT="$LAST" > xm.out 2> xm.log
	l_rc=$?
	check '[ $l_rc = 1 ] && grep -q "CATPLACE, File: $LAST " xm.log && ! grep -q NOTFOUND xm.log && cmp -s xm.out "$LAST"' \
		"/EXTRACT of an entry whose place is wrong (-$MODE): status $l_rc, $(grep -- '-[EWF]-' xm.log)"
done

# ... the other entries of that catalog kept their places: no CATPLACE for them
$VB m-far.bck /EXTRACT=src/d0/bulk > xk.out 2> xk.log
l_rc=$?
check '[ $l_rc = 0 ] && cmp -s xk.out src/d0/bulk && ! grep -q CATPLACE xk.log' "/EXTRACT of an entry catcut left alone: $(grep -- '-[EWF]-' xk.log)"

$VB m-name.bck /EXTRACT=src/nowhere > xn.out 2> xn.log
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "NOTINSTREAM, File: src/nowhere " xn.log && ! grep -q -E "NOTFOUND|CATPLACE" xn.log && [ ! -s xn.out ]' \
	"/EXTRACT of an entry the stream lacks: status $l_rc, $(grep -- '-[EWF]-' xn.log)"

# An entry PRESENT of an incremental saveset has no place: not saved in it - NOTFOUND, not a damaged catalog
$VB k-incr.bck /EXTRACT="$LAST" > xp.out 2> xp.log
l_rc=$?
check '[ $l_rc = 2 ] && grep -q NOTFOUND xp.log && ! grep -q -E "CATPLACE|NOTINSTREAM" xp.log' "/EXTRACT of an entry PRESENT: status $l_rc, $(grep -- '-[EWF]-' xp.log)"

# Its volume missing: the file was lost with it (FILLOST), the catalog is not blamed
rm -rf mv && mkdir mv && cp k-vols.bck* mv/ && rm -f mv/k-vols.bck.004
$VB mv/k-vols.bck /EXTRACT=src/d1/file-with-a-longer-name-150 > xv.out 2> xv.log
l_rc=$?
check '[ $l_rc = 2 ] && grep -q MISSVOL xv.log && grep -q FILLOST xv.log && ! grep -q -E "CATPLACE|NOTINSTREAM|NOTFOUND" xv.log' \
	"/EXTRACT of a file in a missing volume: status $l_rc, $(grep -- '-[EWF]-' xv.log)"

# Bad blocks where its records are: each said once, though the stream is read again; the file lost, the catalog not blamed
#	The block of its FILE record (the first place its name is in), and another of its group (10 blocks and a parity block,
#	from block 1 on: one bad block of a group is rebuilt) - before it, the catalog may begin after it
l_at=$(grep -obUa "$LAST" good.bck | head -1 | cut -d: -f1)
l_b=$(( ${l_at:-0} / 65536 ))
l_o=$(( l_b - 1 ))
[ $(( (l_b - 1) % 11 )) != 0 ] || l_o=$(( l_b + 1 ))
cp good.bck lb.bck
for l_n in $l_o $l_b; do printf 'XXXXXXXXXXXXXXXX' | dd of=lb.bck bs=1 seek=$((l_n * 65536 + 100)) conv=notrunc 2> /dev/null; done
$VB lb.bck /EXTRACT="$LAST" > xb.out 2> xb.log
l_rc=$?
check '[ $l_rc = 2 ] && grep -q BLKLOST xb.log && [ -z "$(grep -o "BLKLOST, Block: [0-9]*" xb.log | sort | uniq -d)" ] && grep -q -E "FILLOST|FILDAMAGED" xb.log \
	&& ! grep -q -E "CATPLACE|NOTINSTREAM|NOTFOUND" xb.log' "/EXTRACT through bad blocks: status $l_rc, $(grep -- '-[EWF]-' xb.log)"

# A saveset cut in the middle of the file: what was written is incomplete - an error, not warnings only
head -c 800000 good.bck > tc.bck
$VB tc.bck /EXTRACT=src/d0/bulk xt.out > xt.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "FILDAMAGED, File: src/d0/bulk " xt.log' "/EXTRACT of a file cut short: status $l_rc, $(grep -- '-[EWF]-' xt.log)"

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
check 'grep -q "Saveset: (standard input) - its catalog holds" v3.log && ! grep -q "Saveset: - " v3.log' "vbkx names a pipe: $(cat v3.log)"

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

#
#	6. The user and group database failing the lookups by name of a restore (EIO of an LDAP): said once for each name
#
rm -rf lk hit
FAULT_NAMERR=5 FAULT_HIT=hit LD_PRELOAD=$SHIM $VB pw.bck lk /OWNER=ORIGINAL > lk.log 2>&1
l_rc=$?
check '[ $l_rc = 1 ] && [ -f hit ] && [ "$(grep -c "NAMELOOKUP, User: $(id -un), errno: 5 " lk.log)" = 1 ] \
	&& [ "$(grep -c "NAMELOOKUP, Group: $(id -gn), errno: 5 " lk.log)" = 1 ] && [ "$(stat -c %u:%g lk/src/d2/big)" = "$(id -u):$(id -g)" ] \
	&& diff -r --no-dereference src lk/src > /dev/null' "a restore whose lookups by name fail: status $l_rc, $(grep -- '-[EWF]-' lk.log | head -4)"

# ENOENT is "no such name" to some modules of NSS: nothing said
rm -rf lk2 hit
FAULT_NAMERR=2 FAULT_HIT=hit LD_PRELOAD=$SHIM $VB pw.bck lk2 /OWNER=ORIGINAL > lk2.log 2>&1
l_rc=$?
check '[ $l_rc = 0 ] && [ -f hit ] && ! grep -q -E "NAMELOOKUP|NOMEM" lk2.log && [ "$(stat -c %u:%g lk2/src/d2/big)" = "$(id -u):$(id -g)" ]' \
	"a restore whose lookups by name say ENOENT: status $l_rc, $(grep -- '-[EWF]-' lk2.log | head -2)"

#
#	7. A saveset of another node, a pipe: named as they are
#
mkdir -p rshbin && ln -sf "$VB" rshbin/vbackup
printf '#!/bin/sh\nshift\nPATH=%s:$PATH exec sh -c "$1"\n' "$S/rshbin" > fakessh && chmod +x fakessh

rm -rf rr1
VBACKUP_RSH=$S/fakessh $VB "node::$S/cut.bck" rr1 > rr1.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "CATCOUNT, Saveset: node::$S/cut.bck - " rr1.log && ! grep -q "standard input" rr1.log' \
	"a restore of a short catalog from node::file: status $l_rc, $(grep -- '-[EWF]-' rr1.log | head -2)"

VBACKUP_RSH=$S/fakessh $VB "node::$S/cut.bck" /COMPARE > rc1.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "CATCOUNT, Saveset: node::$S/cut.bck - " rc1.log && ! grep -q "standard input" rc1.log' \
	"/COMPARE of a short catalog from node::file: status $l_rc, $(grep -- '-[EWF]-' rc1.log | head -2)"

rm -f rj.jnl
VBACKUP_RSH=$S/fakessh $VB "node::$S/cut.bck" /RECORD /JOURNAL=$S/rj.jnl > rj.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "CATCOUNT, Saveset: node::$S/cut.bck - " rj.log && ! grep -q "standard input" rj.log' \
	"the journal rebuild of a short catalog from node::file: status $l_rc, $(grep -- '-[EWF]-' rj.log | head -2)"

head -c 70000 /dev/urandom > junk
VBACKUP_RSH=$S/fakessh $VB "node::$S/junk" /LIST > rn.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "NOTSAVESET, File: node::$S/junk - " rn.log' "/LIST of node::file that is no saveset: status $l_rc, $(grep -- '-[EWF]-' rn.log | head -2)"

cat junk | $VB - /LIST > pn.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "NOTSAVESET, File: (standard input) - " pn.log' "/LIST of a pipe that is no saveset: status $l_rc, $(grep -- '-[EWF]-' pn.log | head -2)"

# A pipe of the volumes, the second left out: MISSVOL names the pipe
rm -rf pv
cat k-vols.bck k-vols.bck.003 | $VB - pv > pv.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "MISSVOL, Volume: 2, Saveset: (standard input) - " pv.log' "a pipe short of a volume: status $l_rc, $(grep -- '-[EWF]-' pv.log | head -2)"

printf 'another passphrase\n' > key2 && chmod 600 key2
cat k-crypt.bck | VBACKUP_KEY_FILE=$S/key2 $VB - /LIST > pk.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "WRONGKEY, Saveset: (standard input) - " pk.log' "a pipe with a wrong passphrase: status $l_rc, $(grep -- '-[EWF]-' pk.log | head -2)"

#
#	8. The journal rebuild from a pipe: the files recorded as from the file itself
#
rm -f jf.jnl jp.jnl jc.jnl
$VB good.bck /RECORD /JOURNAL=$S/jf.jnl > jf.log 2>&1
l_frc=$?
cat good.bck | $VB - /RECORD /JOURNAL=$S/jp.jnl > jp.log 2>&1
l_rc=$?
l_nf=$(grep -o 'RECORDED, Files: [0-9]*' jf.log)
check '[ $l_frc = 0 ] && [ $l_rc = 0 ] && [ -n "$l_nf" ] && [ "$l_nf" != "RECORDED, Files: 0" ] && grep -q "$l_nf," jp.log && ! grep -q -- "-[EWF]-" jp.log \
	&& $VB /JOURNAL=$S/jp.jnl /LIST | grep -q "(standard input)"' "the journal rebuild from a pipe: status $l_rc, $l_nf from the file, $(grep -E -- '-[EWF]-|RECORDED' jp.log | head -2)"

cat cut.bck | $VB - /RECORD /JOURNAL=$S/jc.jnl > jc.log 2>&1
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "CATCOUNT, Saveset: (standard input) - " jc.log' "the journal rebuild of a short catalog from a pipe: status $l_rc, $(grep -- '-[EWF]-' jc.log | head -2)"

rm -f jt.jnl
head -c 100000 good.bck | $VB - /RECORD /JOURNAL=$S/jt.jnl > jt.log 2>&1
l_rc=$?
check '[ $l_rc = 1 ] && grep -q "NOTRAILER, Saveset: (standard input) - " jt.log && grep -q "RECORDED, Files: 0," jt.log' \
	"the journal rebuild from a pipe cut short: status $l_rc, $(grep -E -- '-[EWF]-|RECORDED' jt.log | head -2)"

#
#	9. The lookups by id of a save failing (EIO of an LDAP): said once for each id, the file saved by the number
#
rm -f id.bck hit
FAULT_IDERR=5 FAULT_HIT=hit LD_PRELOAD=$SHIM $VB src id.bck > id.log 2>&1
l_rc=$?
check '[ $l_rc = 1 ] && [ -f hit ] && [ "$(grep -c "NAMELOOKUP, UID: $(id -u), errno: 5 " id.log)" = 1 ] && [ "$(grep -c "NAMELOOKUP, GID: $(id -g), errno: 5 " id.log)" = 1 ] \
	&& [ "$(grep -c NAMELOOKUP id.log)" = 2 ] && $VB id.bck /LIST /FULL | grep -q -F "Owner: ?:? ($(id -u),$(id -g))"' \
	"a save whose lookups by id fail: status $l_rc, $(grep -- '-[EWF]-' id.log | head -3), $($VB id.bck /LIST /FULL 2>&1 | grep -m1 Owner)"

rm -f id2.bck hit
FAULT_IDERR=2 FAULT_HIT=hit LD_PRELOAD=$SHIM $VB src id2.bck > id2.log 2>&1
l_rc=$?
check '[ $l_rc = 0 ] && [ -f hit ] && ! grep -q -E "NAMELOOKUP|NOMEM" id2.log' "a save whose lookups by id say ENOENT: status $l_rc, $(grep -- '-[EWF]-' id2.log | head -2)"

#
#	10. /EXTRACT of a directory: NOTREGULAR alone; a place in a SOLID chain that is not the file's: CATPLACE
#
$VB good.bck /EXTRACT=src/d0 > xd.out 2> xd.log
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "NOTREGULAR, File: src/d0 " xd.log && [ "$(grep -c -- "-[EWF]-" xd.log)" = 1 ] && [ ! -s xd.out ]' \
	"/EXTRACT of a directory: status $l_rc, $(grep -- '-[EWF]-' xd.log)"

# The second name of a hard link: its contents are under the first name - said so
mkdir -p hl && echo linked > hl/a && ln hl/a hl/b
$VB hl hl.bck > hl.log 2>&1
$VB hl.bck /EXTRACT=hl/b > xh.out 2> xh.log
l_rc=$?
check '[ $l_rc = 2 ] && grep -q "NOTREGULAR, File: hl/b - is a hard link: its contents are stored under hl/a " xh.log && [ ! -s xh.out ]' \
	"/EXTRACT of the second name of a hard link: status $l_rc, $(grep -- '-[EWF]-' xh.log)"

# Small files of text: several SOLIDs one after the other (256 KB each), the last file in a later one than the first
mkdir -p sol/t
for i in $(seq 1 90); do seq 1 1500 | sed "s/^/line $i /" > sol/t/f$(printf %03d $i); done
$VB sol so.bck /DATA_FORMAT=COMPRESSED > so.log 2>&1
l_rc=$?
$CUT -chain so.bck sc.bck > sc.log 2>&1
l_crc=$?
check '[ $l_rc = 0 ] && [ $l_crc = 0 ] && [ -s sc.bck ]' "catcut -chain: save $l_rc, $(cat so.log sc.log | grep -v -- '-I-' | head -2)"

$VB so.bck /EXTRACT=sol/t/f090 > xs0.out 2> xs0.log
l_rc=$?
check '[ $l_rc = 0 ] && cmp -s xs0.out sol/t/f090 && ! grep -q -- "-[EWF]-" xs0.log' "/EXTRACT from a SOLID, the catalog whole: status $l_rc, $(grep -- '-[EWF]-' xs0.log)"

$VB sc.bck /EXTRACT=sol/t/f090 > xs.out 2> xs.log
l_rc=$?
check '[ $l_rc = 1 ] && grep -q "CATPLACE, File: sol/t/f090 " xs.log && cmp -s xs.out sol/t/f090' "/EXTRACT of a place in a SOLID chain that is not the file's: status $l_rc, $(grep -- '-[EWF]-' xs.log)"

# ... the others kept their places, in the first SOLID and in a later one: nothing said
for l_f in sol/t/f001 sol/t/f089; do
	$VB sc.bck /EXTRACT=$l_f > xs1.out 2> xs1.log
	l_rc=$?
	check '[ $l_rc = 0 ] && cmp -s xs1.out $l_f && ! grep -q -- "-[EWF]-" xs1.log' "/EXTRACT of $l_f, its place right: status $l_rc, $(grep -- '-[EWF]-' xs1.log)"
done

tap_end
