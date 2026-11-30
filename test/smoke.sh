#!/bin/sh
#+++
#
#	FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
#
#	MODULE:		test/smoke.sh
#
#	ABSTRACT:	Functional checks of the VBACKUP utility: save, restore
#			and compare of a tree with every kind of file and
#			attribute; /LIST in its formats; /VERIFY; volumes; the
#			repair of a damaged saveset and the report of a lost
#			block; wildcards and "..."; /SELECT, /EXCLUDE; /EXTRACT;
#			/REPLACE; the nodump flag; a saveset cut short; the
#			standard output; the completion codes.
#
#	DESCRIPTION:	VBACKUP names the image, SCRATCH a directory the script
#			may fill and remove - it must be on ext4 or xfs: user
#			xattrs and chattr flags exist there, not on tmpfs.
#			Run as root the owner and the immutable flag are
#			checked as well; as anybody else they are skipped.
#
#			A failing check prints %VBACKUP-E-SMOKE and the script
#			goes on; the completion code is the number of failures.
#			KEEP=1 leaves the scratch directory for a look.
#
#	AUTHOR:		StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
#
#	CREATION DATE:	 3-OCT-2026
#
#	MODIFICATION HISTORY:
#
#		29-NOV-2026	RRL	X-26 : The ring of the compression (VBACKUP_ZTHREADS=4) on a saveset
#						that fails - /dev/full, /SOLID and /NOSOLID, and a pipe closed
#						in the middle of the save - and on one that completes: under
#						LeakSanitizer the catalog entries and the groups of small
#						files it held leaked (status 1, not 2).
#
#		29-NOV-2026	RRL	X-25 : The hard link line of /FORMAT=LS wants the mode of the file
#						(stat -c %A), not a fixed -rw-r--r--: under umask 002 the
#						check failed with the listing right.
#
#		29-NOV-2026	RRL	X-24 : The numbers of X.01-26 ($SCAN_FAO): /BY_OWNER=4294967296
#						and /VOLUME_SIZE=4GX refused with BADNUM and the column,
#						a junk VBACKUP_PREFETCH warned of and the save done;
#						/GROUP_SIZE=010 is still octal 8 (CLI$K_NUM).
#
#		27-OCT-2026	CLD	X-23 : The page cache behind the read-ahead is not looked at
#						when the scratch is on tmpfs: its pages cannot be
#						dropped (GGW2, X01-25).
#
#		 7-OCT-2026	RRL	X-22 : Nothing left out without a word: the files of an
#						unknown record named (NOTINSTREAM, /COMPARE, vbkx); a
#						SOLID cut by a lost block gives back what is before it;
#						a byte past PAYLEN does not spoil the repair of a group;
#						an encrypted saveset with a forged ETRAILER is restored.
#
#		 7-OCT-2026	RRL	X-21 : SOLID smaller than /NOSOLID: the small files alone, 8 KB
#						blocks - with a big random file next to them the gain
#						could round away to the same number of blocks.
#
#		 7-OCT-2026	RRL	X-20 : SOLID (format.md 6.12): version 3, the tree back, members
#						by the catalog, /NOSOLID; a SOLID lost - its
#						members said, the rest whole.
#
#		 6-OCT-2026	RRL	X-19 : /LEVEL: every codec saved, listed, restored, compared,
#						verified; a forged block of compressed data - its file said,
#						never given wrong.
#
#		 6-OCT-2026	RRL	X-17 : The cold-file check tried three times: on a loaded host
#						the eviction before the save is not always done at once.
#
#		 6-OCT-2026	RRL	X-16 : An output .../full in an existing directory is a name.
#
#		 5-OCT-2026	RRL	X-14 : /PARITY: three bad blocks of a group rebuilt, four
#					lost, version 2, /TRANSFER, the refusals; vbkx.
#
#		 5-OCT-2026	RRL	X-13 : /LIST/FULL glued, a listing.
#
#		 5-OCT-2026	RRL	X-11 : Volumes through a pipe; a saveset copied block for
#					block (the same bytes, encrypted, no key; a bad
#					block copied and said); node::file through a
#					stand-in for ssh: save /VERIFY, restore, an error.
#
#		 5-OCT-2026	RRL	X-09 : /LIST /SELECT; /VERIFY and /DELETE with the standard
#					output refused.
#
#		 5-OCT-2026	RRL	X-08 : A saveset through a pipe: restore, listing,
#					/EXTRACT, encrypted and compressed, a bad block
#					repaired, a pipe cut short, /VOLUME_SIZE refused,
#					vbkx -.
#
#		 5-OCT-2026	RRL	X-06 : /ENCRYPT: save, list, restore, compare, /VERIFY,
#					volumes and compression; a wrong passphrase, no
#					key, a key file others may read; a forged block
#					(CRC right) rebuilt; vbkx -k.  The words of the
#					command: MAXPARM, glued qualifiers, wildcards,
#					.sav, a copy not into itself.
#
#		 4-OCT-2026	RRL	X-04 : /PHYSICAL: an image file, and loop devices as root
#					(the guards, the gaps zeroed, nothing beyond).
#					/IMAGE: an ext4 volume made again on a loop
#					device - the tree, the root, label and UUID.
#					/ORIGINAL (two bases), /DELETE (only after a
#					clean /VERIFY).  umount of a loop device tried
#					again: udev holds it a moment (TTR-GGW1).
#
#		 4-OCT-2026	RRL	X-04 : TAP=1 - the Test Anything Protocol (test/tap.sh).
#
#		 4-OCT-2026	RRL	X-04 : /DATA_FORMAT=COMPRESSED: smaller, the same tree,
#					the same listing, deterministic; vbkx reads it.
#
#		 3-OCT-2026	RRL	X-03 : Stage 3: the writer thread - a save without
#					it gives the same saveset contents, a volume
#					switch through the queue, a write error that
#					comes late is still reported.  The read-ahead
#					of files: the same saveset without it, a cold
#					file stays out of the page cache.  VBKX, the
#					stand-alone extractor (VBKX names it).  Two
#					saves of one tree list the same; counted XATTR
#					names; the journal in the order of its names.
#
#		 3-OCT-2026	RRL	X-02 : Stage 2: /RECORD, /SINCE=BACKUP, incremental
#					savesets restored /INCREMENTAL, the journal
#					listed and rebuilt, the copy disk to disk.
#					The base in a listing is absolute now; a file
#					given with a directory is copied there.
#
#		 3-OCT-2026	RRL	X-01 : Initial version.
#
#---

VB=${VBACKUP:?"VBACKUP must name the image"}
S=${SCRATCH:?"SCRATCH must name a scratch directory"}

#	ok, fail, check, bail, tap_end - plain output, or TAP with TAP=1
TAPNAME=SMOKE
. "$(dirname "$0")/tap.sh"

#	An immutable file cannot be removed: the flag goes first, whatever happened
wipe ()	{ [ -e "$1" ] && chattr -R -i "$1" 2>/dev/null; rm -rf "$1"; }
cleanup () { wipe "$S"; }
[ -n "$KEEP" ] || trap cleanup EXIT

cleanup
mkdir -p "$S" || exit 1
cd "$S" || exit 1

ROOT=0
[ "$(id -u)" = 0 ] && ROOT=1

#
#	The tree: every kind of file, every kind of attribute
#
T=src/tree
mkdir -p $T/sub/deep $T/empty-dir
echo hello > $T/a.txt
: > $T/empty
head -c 300000 /dev/urandom > $T/sub/rand.bin
head -c 3000000 /dev/urandom > $T/big.bin
truncate -s 50M $T/sparse
printf 'middle' | dd of=$T/sparse bs=1 seek=20000000 conv=notrunc 2>/dev/null
ln -s a.txt $T/link
ln -s /nonexistent/target $T/dangling
ln $T/a.txt $T/sub/hard
mkfifo $T/fifo
echo x > "$T/sub/deep/имя с пробелом"
LONG=$(printf 'n%.0s' $(seq 1 200))
echo long > "$T/sub/$LONG"
chmod 750 $T/sub
chmod 4755 $T/big.bin
python3 -c "import os; os.setxattr('$T/a.txt', 'user.test', b'value1'); os.setxattr('$T/sub', 'user.dir', b'd')" 2>/dev/null \
	|| echo "%VBACKUP-W-SMOKE, no user xattrs here: $(stat -f -c %T .)"
command -v setfacl >/dev/null && setfacl -m u:nobody:r $T/sub/rand.bin && setfacl -d -m u:nobody:rx $T/sub/deep
touch -d '2001-02-03 04:05:06.789' $T/a.txt $T/sub/deep
echo nodump > $T/nodump.txt
chattr +d $T/nodump.txt 2>/dev/null || echo "%VBACKUP-W-SMOKE, no chattr flags here"
[ $ROOT = 1 ] && chown 65534:65534 $T/empty && chattr +i $T/empty

#	The state of a tree, for comparing two: types, modes, sizes, times, links
state () {
	( cd "$1" && {
	find . -type f ! -name nodump.txt -printf 'f %m %s %T@ %U %P\n'
	find . -type d -printf 'd %m %T@ %P\n'
	find . -type l -printf 'l %l %T@ %P\n'
	find . -type p -printf 'p %m %T@ %P\n'
	} | sort )
}

same_tree () {
	[ "$(state "$1")" = "$(state "$2")" ] || return 1

	( cd "$1" && find . -type f ! -name nodump.txt ) | while read -r F; do
		cmp -s "$1/$F" "$2/$F" || { echo "  differs: $F"; return 1; }
	done
}

#
#	1. Save, list, restore, compare
#
$VB src/tree x.bck > save.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "save: completion code, $(cat save.log)"
check '[ -s x.bck ]' "save: no saveset"

$VB x.bck /LIST > list.txt 2>&1
check '[ $? = 0 ]' "list: completion code"
check 'grep -q "^tree/a.txt " list.txt' "list: tree/a.txt not listed"
check 'grep -q "Total of" list.txt && grep -q "End of save set" list.txt' "list: no totals"
check '! grep -q nodump.txt list.txt' "list: a nodump file was saved"

$VB x.bck /LIST /FORMAT=LS > ls.txt
check 'grep -q "^lrwxrwxrwx .* tree/link -> a.txt$" ls.txt' "list /FORMAT=LS: symlink line"
check 'grep -q "^-rwsr-xr-x .* tree/big.bin$" ls.txt' "list /FORMAT=LS: setuid file line"
#	The mode as ls -l prints it for the file itself: it comes from the umask of the run, not a fixed -rw-r--r--
l_mode=$(stat -c %A src/tree/sub/hard)
check 'grep -Eq "^$l_mode +2 .* [0-9]{2}-[0-9]{2}-[0-9]{4} [0-9:]{8} tree/sub/hard -> tree/a.txt$" ls.txt' \
	"list /FORMAT=LS: hard link line (want mode $l_mode, 2 links)
$(grep ' tree/sub/hard' ls.txt)"

$VB x.bck /LIST /FULL > full.txt
check 'grep -q "Checksum:" full.txt' "list /FULL: no checksum"

$VB x.bck out > rest.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "restore: completion code, $(cat rest.log)"
check 'same_tree src/tree out/tree' "restore: the tree differs"
check '[ "$(stat -c %i out/tree/a.txt)" = "$(stat -c %i out/tree/sub/hard)" ]' "restore: hard link lost"
check '[ "$(du -k out/tree/sparse | cut -f1)" -lt 1000 ]' "restore: the sparse file is not sparse"
check '[ "$(python3 -c "import os; print(os.getxattr(\"out/tree/a.txt\", \"user.test\").decode())" 2>/dev/null)" = value1 ]' \
	"restore: user xattr lost"
check '[ "$(python3 -c "import os; print(os.getxattr(\"out/tree/sub\", \"user.dir\").decode())" 2>/dev/null)" = d ]' \
	"restore: user xattr of a directory lost"

if command -v getfacl >/dev/null; then
	check '[ "$(getfacl -c src/tree/sub/rand.bin)" = "$(getfacl -c out/tree/sub/rand.bin)" ]' "restore: ACL lost"
	check '[ "$(getfacl -c src/tree/sub/deep)" = "$(getfacl -c out/tree/sub/deep)" ]' "restore: default ACL lost"
fi

if [ $ROOT = 1 ]; then
	check 'lsattr -d out/tree/empty | grep -q "^....i"' "restore: immutable flag lost"
	check '[ "$(stat -c %u:%g out/tree/empty)" = 65534:65534 ]' "restore: owner lost"
fi

$VB x.bck src /COMPARE > cmp.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "compare: completion code, $(cat cmp.log)"

$VB x.bck /COMPARE > cmp2.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "compare against the bases: completion code, $(cat cmp2.log)"

echo changed > src/tree/sub/rand.bin.tmp && cp src/tree/a.txt a.save && echo HELLO > src/tree/a.txt
$VB x.bck src /COMPARE > cmp3.log 2>&1
check '[ $? = 2 ] && grep -q COMPARERR cmp3.log' "compare: a difference not found"
cp a.save src/tree/a.txt && touch -d '2001-02-03 04:05:06.789' src/tree/a.txt && rm -f src/tree/sub/rand.bin.tmp

#
#	2. Restore over what is there: /REPLACE
#
$VB x.bck out /SELECT=tree/a.txt > repl.log 2>&1
check '[ $? = 1 ] && grep -q FILEEXISTS repl.log' "restore over a file: no FILEEXISTS"
$VB x.bck out /SELECT=tree/a.txt /REPLACE > repl2.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "restore /REPLACE: completion code, $(cat repl2.log)"

#
#	3. /VERIFY, volumes, the repair of a block, a lost block
#
$VB src/tree v.bck /VERIFY /VOLUME_SIZE=300K /BLOCK_SIZE=16384 /GROUP_SIZE=4 > ver.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "save /VERIFY /VOLUME_SIZE: completion code, $(cat ver.log)"
check '[ -s v.bck.003 ]' "save /VOLUME_SIZE: fewer than 3 volumes"

$VB v.bck vout > vrest.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && same_tree src/tree vout/tree' "restore of volumes: differs, $(cat vrest.log)"

#	Block 3 of volume 2 zeroed: one block of a group, rebuilt from the XOR block
dd if=/dev/zero of=v.bck.002 bs=16384 seek=3 count=1 conv=notrunc 2>/dev/null
wipe vout
$VB v.bck vout > vfix.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && grep -q BLKFIXED vfix.log && same_tree src/tree vout/tree' "repair of a block: $(cat vfix.log)"

#	Blocks 1 and 2 of volume 3 zeroed: two of one group, lost
dd if=/dev/zero of=v.bck.003 bs=16384 seek=1 count=2 conv=notrunc 2>/dev/null
wipe vout
$VB v.bck vout > vlost.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q BLKLOST vlost.log && grep -q FILDAMAGED vlost.log' "lost blocks: not reported, $(cat vlost.log)"
check '[ -s vout/tree/a.txt ]' "lost blocks: the files elsewhere were not restored"

#
#	4. Wildcards and "...", /EXCLUDE, /SELECT
#
$VB 'src/tree/.../*.txt' w.bck > w.log 2>&1
$VB w.bck /LIST /FORMAT=LS > w.txt
check 'grep -q " a.txt$" w.txt && ! grep -q "rand.bin" w.txt' "wildcards: wrong selection"
$VB w.bck /LIST > w2.txt
check 'grep -q "^Base: *$S/src/tree$" w2.txt' "wildcards: wrong base (an absolute one expected)"

$VB src/tree e.bck '/EXCLUDE=(*.bin,*/deep)' > e.log 2>&1
$VB e.bck /LIST /FORMAT=LS > e.txt
check '! grep -q "\.bin$" e.txt && ! grep -q "deep" e.txt && grep -q "tree/a.txt$" e.txt' "/EXCLUDE: wrong selection"

$VB x.bck sel '/SELECT=*.bin' > sel.log 2>&1
check '[ -f sel/tree/big.bin ] && [ ! -f sel/tree/a.txt ]' "restore /SELECT: wrong selection"

#
#	5. /EXTRACT
#
$VB x.bck /EXTRACT=tree/sub/rand.bin > ext.bin 2> ext.log
check 'cmp -s ext.bin src/tree/sub/rand.bin' "/EXTRACT to stdout: differs, $(cat ext.log)"
$VB x.bck sp.out /EXTRACT=tree/sparse > ext2.log 2>&1
check 'cmp -s sp.out src/tree/sparse' "/EXTRACT of a sparse file: differs"
$VB x.bck /EXTRACT=tree/nothing > /dev/null 2> ext3.log
check '[ $? = 2 ] && grep -q NOTFOUND ext3.log' "/EXTRACT of a missing name: no NOTFOUND"

#
#	6. The nodump flag, /IGNORE=NOBACKUP
#
$VB src/tree nd.bck /IGNORE=NOBACKUP > nd.log 2>&1
check '$VB nd.bck /LIST | grep -q nodump.txt' "/IGNORE=NOBACKUP: the nodump file is missing"

#
#	7. A saveset cut short, the standard output, a file that is no saveset
#
cp x.bck cut.bck && truncate -s 262144 cut.bck
$VB cut.bck cout > cut.log 2>&1
check 'grep -q NOTRAILER cut.log && [ -f cout/tree/a.txt ]' "cut saveset: $(cat cut.log)"

$VB src/tree - > stdout.bck 2> std.log
l_rc=$?; check '[ $l_rc = 0 ] && $VB stdout.bck /LIST | grep -q "tree/a.txt"' "save to the standard output: $(cat std.log)"

$VB list.txt somewhere > nots.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && cmp -s list.txt somewhere/list.txt' "a file to a directory is a copy: $(cat nots.log)"
$VB list.txt /LIST > nots2.log 2>&1
check '[ $? = 2 ]' "a text file listed as a saveset"

#
#	8. A forged saveset: names that climb out, a link to go through
#
python3 - evil.bck <<'PYEOF'
import struct, sys, zlib
B = 8192; P = B - 64; UU = b'\x11' * 16
def tlv(t, v): return struct.pack('<HI', t, len(v)) + v
def rec(t, body): return struct.pack('<HHI', t, 0, len(body)) + body
def blk(typ, no, recoff, pay):
	h = b'VBKB' + struct.pack('<HHIBBH', 64, 1, B, typ, 0, 0) + UU + struct.pack('<QIIIIII', no, 1, recoff, len(pay), 0xFFFFFFFF, 0, 0)
	b = bytearray(h + pay + bytes(P - len(pay)))
	struct.pack_into('<I', b, 60, zlib.crc32(bytes(b)))
	return bytes(b)
def file(no, path, ftype, link=b''):
	t = tlv(1, struct.pack('<I', no)) + tlv(2, path) + tlv(3, bytes([ftype])) + tlv(4, struct.pack('<I', 0o644))
	t += tlv(5, struct.pack('<I', 0)) + tlv(6, struct.pack('<I', 0)) + tlv(9, struct.pack('<Q', 4)) + tlv(10, struct.pack('<qI', 0, 0))
	return rec(2, t + (tlv(15, link) if link else b''))
def data(no): return rec(3, struct.pack('<IIQ', no, 0, 0) + b'pwnd') + rec(4, tlv(1, struct.pack('<I', no)) + tlv(9, struct.pack('<Q', 4)) + tlv(32, struct.pack('<I', zlib.crc32(b'pwnd'))))
summ = rec(1, tlv(71, struct.pack('<I', 0)))
stream = summ + file(1, b'../evil', 1) + data(1) + file(2, b'/tmp/vbackup-evil', 1) + data(2)
stream += file(3, b'l', 3, sys.argv[1].encode() and b'../escape') + rec(4, tlv(1, struct.pack('<I', 3)))
stream += file(4, b'l/inside', 1) + data(4) + rec(6, b'')
open(sys.argv[1], 'wb').write(blk(3, 0, 0, summ) + blk(1, 1, 0, stream))
PYEOF
mkdir -p evil/out
$VB evil.bck evil/out /REPLACE > evil.log 2>&1
check '[ ! -e evil/evil ] && [ ! -e /tmp/vbackup-evil ] && [ ! -e evil/escape ]' "a forged saveset wrote outside the output directory"
check '[ "$(grep -c OPENOUT evil.log)" = 3 ]' "a forged saveset: the refusals not reported, $(cat evil.log)"

#
#	9. The journal and the incremental saves: /RECORD, /SINCE=BACKUP
#
J=$S/test.jnl
I=inc/tree
mkdir -p inc
mkdir -p $I/d1 $I/d2
echo keep > $I/keep.txt; echo modify > $I/modify.txt; echo gone > $I/gone.txt; echo old > $I/old-name.txt
echo chmod > $I/chmod.txt; echo inner > $I/d2/inner.txt; echo x > $I/d1/x.txt

$VB inc/tree f.bck /RECORD /JOURNAL=$J > f.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && grep -q RECORDED f.log && [ -s $J ]' "full /RECORD: $(cat f.log)"
check '! $VB f.bck /LIST | grep -q "unchanged file" && $VB f.bck /LIST | grep -q "^Kind: *full"' "a full save lists present entries, or is not full"

#	Nothing changed: an incremental saves no file, lists them all as present
$VB inc/tree i0.bck /SINCE=BACKUP /JOURNAL=$J > i0.log 2>&1
check '[ $? = 0 ] && [ -z "$($VB i0.bck /LIST /FORMAT=LS | grep -v "^d")" ]' "incremental of an unchanged tree saved files"
check '$VB i0.bck /LIST | grep -q "^Kind: *incremental" && $VB i0.bck /LIST | grep -q "unchanged files present"' "incremental: kind or present count not listed"

sleep 1
echo modified > $I/modify.txt
rm $I/gone.txt
mv $I/old-name.txt $I/new-name.txt
chmod 600 $I/chmod.txt
echo added > $I/added.txt
rm -rf $I/d2

$VB inc/tree i1.bck /SINCE=BACKUP /RECORD /JOURNAL=$J > i1.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "incremental /RECORD: $(cat i1.log)"
$VB i1.bck /LIST /FORMAT=LS | grep -v '^d' | sed 's/.* //' | sort > i1.names
check '[ "$(tr "\n" " " < i1.names)" = "tree/added.txt tree/chmod.txt tree/modify.txt tree/new-name.txt " ]' \
	"incremental saved the wrong files: $(tr '\n' ' ' < i1.names)"

#	The chain restored: the full, then the incremental, /INCREMENTAL
$VB f.bck,i1.bck chain /INCREMENTAL > chain.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && same_tree inc/tree chain/tree' "chain /INCREMENTAL: the tree differs from the source, $(cat chain.log)"
check '[ ! -e chain/tree/gone.txt ] && [ ! -e chain/tree/old-name.txt ] && [ ! -e chain/tree/d2 ]' "chain /INCREMENTAL: removed files are still there"

#	The incremental alone over an empty directory: what it does not hold is MISSING
$VB i1.bck alone /INCREMENTAL > alone.log 2>&1
check 'grep -q "MISSING.*keep.txt" alone.log' "an incremental without its full: no MISSING, $(cat alone.log)"

#	/INCREMENTAL refuses a saveset of X01-01 make (no KIND): the cut saveset of section 7 has no catalog either
mkdir -p refuse/tree && echo mine > refuse/tree/mine.txt
$VB cut.bck refuse /INCREMENTAL > refuse.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q NOTINCR refuse.log && [ -f refuse/tree/mine.txt ]' "/INCREMENTAL without a catalog was not refused: $(cat refuse.log)"

#	A selection beside /INCREMENTAL is refused: the cleaning would reach beyond it
$VB f.bck,i1.bck sel2 /INCREMENTAL '/SELECT=*.txt' > sel2.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q CONFQUAL sel2.log && [ ! -e sel2 ]' "/INCREMENTAL with /SELECT not refused: $(cat sel2.log)"

#	The journal listed, and rebuilt from the catalogs
$VB /JOURNAL=$J /LIST > jl.txt 2>&1
check 'grep -q "Total of 2 savesets" jl.txt' "journal listing: $(cat jl.txt)"
$VB /JOURNAL=$J /LIST /FULL '/SELECT=*added*' > jl2.txt 2>&1
check 'grep -q "added.txt" jl2.txt && ! grep -q "keep.txt" jl2.txt' "journal /FULL /SELECT: $(cat jl2.txt)"

rm -f $J
$VB f.bck,i1.bck /RECORD /JOURNAL=$J > rb.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && grep -q RECORDED rb.log' "journal rebuild: $(cat rb.log)"
$VB inc/tree i2.bck /SINCE=BACKUP /JOURNAL=$J > i2.log 2>&1
check '[ -z "$($VB i2.bck /LIST /FORMAT=LS | grep -v "^d")" ]' "after the rebuild /SINCE=BACKUP still saved files"

#	A file touched after the last /RECORD is taken by the next /SINCE=BACKUP
$VB inc/tree j.bck /SINCE=BACKUP /RECORD /JOURNAL=$J > /dev/null 2>&1
touch inc/tree/keep.txt
$VB inc/tree i3.bck /SINCE=BACKUP /JOURNAL=$J > /dev/null 2>&1
check '$VB i3.bck /LIST /FORMAT=LS | grep -q "tree/keep.txt$"' "a touched file was not taken by /SINCE=BACKUP"

#
#	10. The copy, disk to disk
#
$VB src/tree cpy /VERIFY > cpy.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && same_tree src/tree cpy/tree' "copy: the tree differs, $(cat cpy.log)"
check '[ "$(stat -c %i cpy/tree/a.txt)" = "$(stat -c %i cpy/tree/sub/hard)" ]' "copy: hard link lost"
check '[ "$(du -k cpy/tree/sparse | cut -f1)" -lt 1000 ]' "copy: the sparse file is not sparse"
check '[ "$(python3 -c "import os; print(os.getxattr(\"cpy/tree/a.txt\", \"user.test\").decode())" 2>/dev/null)" = value1 ]' "copy: xattr lost"

#	A copy into the tree it copies does not copy itself
mkdir -p src/tree/into
$VB src/tree src/tree/into > into.log 2>&1
check '[ ! -e src/tree/into/tree/into ]' "copy into itself recursed"
wipe src/tree/into

#
#	11. The writer thread
#
VBACKUP_PIPELINE=0 $VB src/tree nopipe.bck /VOLUME_SIZE=1000000 > /dev/null 2>&1
check '[ $? = 0 ]' "a save without the writer thread failed"
$VB src/tree pipe.bck /VOLUME_SIZE=1000000 > /dev/null 2>&1
check '[ $? = 0 ] && [ -e pipe.bck.003 ]' "a save over volumes through the writer thread failed"
check '[ "$($VB pipe.bck /LIST /FORMAT=LS | sort)" = "$($VB nopipe.bck /LIST /FORMAT=LS | sort)" ]' "with and without the thread the listings differ"
$VB pipe.bck rpipe > /dev/null 2>&1
check '[ $? = 0 ] && same_tree src/tree rpipe/tree' "the saveset of the writer thread does not restore the tree"
#	The read-ahead of files: the same saveset with and without it; under a time filter too
VBACKUP_PREFETCH=0 $VB src/tree nopre.bck > /dev/null 2>&1
VBACKUP_PREFETCH=4 $VB src/tree pre.bck > /dev/null 2>&1
check '[ "$($VB pre.bck /LIST /FORMAT=LS | sort)" = "$($VB nopre.bck /LIST /FORMAT=LS | sort)" ]' "with and without the read-ahead the listings differ"
VBACKUP_PREFETCH=4 $VB src/tree pres.bck /SINCE=TODAY > /dev/null 2>&1
check '[ $? = 0 ]' "the read-ahead under a time filter failed"
VBACKUP_PREFETCH=4 $VB src/tree cpre > /dev/null 2>&1
check '[ $? = 0 ] && same_tree src/tree cpre/tree' "a copy with the read-ahead differs"

#	A cold file read ahead is still dropped behind the save; a warm one stays.  A tmpfs keeps
#	its pages in the page cache whatever is advised: there is nothing to look at there
if [ "$(stat -f -c %T .)" = tmpfs ]; then
	echo "%VBACKUP-W-SMOKE, the scratch is on tmpfs: the page cache behind the read-ahead not checked"
elif command -v fincore > /dev/null 2>&1; then
	mkdir -p cold && for i in 1 2 3 4 5 6 7 8; do head -c 200000 /dev/urandom > cold/f$i; done
	sync

	#	Evicted, saved, looked at - up to three times: a regression stays, a busy host's delay does not
	for TRY in 1 2 3; do
		python3 -c 'import os,sys
for f in sys.argv[1:]:
    fd=os.open(f,os.O_RDONLY); os.posix_fadvise(fd,0,0,os.POSIX_FADV_DONTNEED); os.close(fd)' cold/f*
		VBACKUP_PREFETCH=4 $VB cold cold.bck /REPLACE > /dev/null 2>&1
		[ "$(fincore -nb -o RES cold/f* | awk "{s+=\$1} END {print s+0}")" = 0 ] && break
		sleep 2
	done
	check '[ "$(fincore -nb -o RES cold/f* | awk "{s+=\$1} END {print s+0}")" = 0 ]' "a cold file read ahead stayed in the page cache (3 tries)"
	cat cold/f* > /dev/null
	VBACKUP_PREFETCH=4 $VB cold cold.bck /REPLACE > /dev/null 2>&1
	check '[ "$(fincore -nb -o RES cold/f* | awk "{s+=\$1} END {print s+0}")" -ge 1600000 ]' "a warm file was dropped from the page cache"
fi

#	EXTRACT seeks to the catalog, then to the file in the same group: read once, a repair reported once
mkdir -p sk/t && echo one > sk/t/f1 && head -c 100000 /dev/urandom > sk/t/r.bin
$VB sk/t sk.bck > /dev/null 2>&1
python3 -c 'f=open("sk.bck","r+b"); f.seek(65536+200); f.write(b"\xff"*50)'
$VB sk.bck /EXTRACT=t/r.bin 2> sk.log | cmp -s - sk/t/r.bin
l_rc=$?; check '[ $l_rc = 0 ] && [ "$(grep -c BLKFIXED sk.log)" = 1 ]' "EXTRACT through a repaired group: $(cat sk.log)"

if [ -w /dev/full ]; then
	$VB src/tree /dev/full /SAVE_SET /REPLACE > full.log 2>&1
	l_rc=$?; check '[ $l_rc = 2 ] && grep -q "WRITERR.*errno: 28" full.log' "a write error of the thread was not reported: $(cat full.log)"
	VBACKUP_PIPELINE=0 $VB src/tree /dev/full /SAVE_SET /REPLACE > full0.log 2>&1
	check '[ $? = 2 ] && grep -q "WRITERR.*errno: 28" full0.log' "a write error without the thread was not reported"
fi

#	The ring of the compression with a saveset that fails: the catalog entries and the groups of small
#	files it holds, the entry of the file in hand, all let go (a sanitizer build: LeakSanitizer makes
#	the status 1, and a use after free stops it); then a pipe closed in the middle, then a save that completes
mkdir -p zfull && for i in $(seq 1 600); do head -c $((i * 7 % 3000 + 10)) /dev/urandom > zfull/f$i; done
head -c 700000 /dev/urandom > zfull/big
if [ -w /dev/full ]; then
	for l_q in /SOLID /NOSOLID; do
		VBACKUP_ZTHREADS=4 $VB zfull /dev/full /SAVE_SET /REPLACE /DATA_FORMAT=COMPRESSED $l_q > zfull.log 2>&1
		l_rc=$?; check '[ $l_rc = 2 ] && grep -q "WRITERR.*errno: 28" zfull.log' "compressed $l_q onto /dev/full: status $l_rc, $(cat zfull.log)"
	done
fi
( trap '' PIPE; VBACKUP_ZTHREADS=4 $VB zfull - /SAVE_SET /DATA_FORMAT=COMPRESSED 2> zpipe.log; echo $? > zpipe.rc ) | head -c 100000 > /dev/null
check '[ "$(cat zpipe.rc)" = 2 ] && grep -q "WRITERR.*errno: 32" zpipe.log' "compressed into a pipe closed early: status $(cat zpipe.rc), $(cat zpipe.log)"
VBACKUP_ZTHREADS=4 $VB zfull zfull.bck /DATA_FORMAT=COMPRESSED /VERIFY > zfull.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "compressed save on 4 threads: status $l_rc, $(cat zfull.log)"

#	Determinism: the same tree saved twice lists the same, attributes and all, but for the date;
#	the same files recorded in another order make the same journal
python3 -c 'import os; os.setxattr("src/tree/a.txt", "user.zz", b"2"); os.setxattr("src/tree/a.txt", "user.aa", b"1")' 2>/dev/null
$VB src/tree det1.bck > /dev/null 2>&1
$VB src/tree det2.bck > /dev/null 2>&1
check '[ "$($VB det1.bck /LIST /FULL | grep -v "^Date:\|^Save set:\|^Command:")" = "$($VB det2.bck /LIST /FULL | grep -v "^Date:\|^Save set:\|^Command:")" ]' "two saves of one tree list differently"
$VB det1.bck det1 > /dev/null 2>&1
check '[ "$(python3 -c "import os; print(os.getxattr(\"det1/tree/a.txt\", \"user.aa\").decode() + os.getxattr(\"det1/tree/a.txt\", \"user.zz\").decode())" 2>/dev/null)" = 12 ] || [ -z "$(python3 -c "import os; print(os.listxattr(\"src/tree/a.txt\"))" 2>/dev/null | grep user.aa)" ]' "counted xattr names: not restored"
mkdir -p jdet && echo a > jdet/a && echo b > jdet/b
$VB jdet jd1.bck /RECORD /JOURNAL=jd1.jnl > /dev/null 2>&1
$VB jd1.bck /RECORD /JOURNAL=jd2.jnl > /dev/null 2>&1
#	(the bytes differ by the times of the commit; the files must not)
check '[ "$($VB /JOURNAL=jd1.jnl /LIST /FULL | grep jdet | sed "s/ [0-9-]*-20[0-9][0-9] [0-9:.]*//g")" = "$($VB /JOURNAL=jd2.jnl /LIST /FULL | grep jdet | sed "s/ [0-9-]*-20[0-9][0-9] [0-9:.]*//g")" ]' "the journal depends on the order its files came in"

#	/DATA_FORMAT=COMPRESSED: smaller, the same tree back, the same listing; deterministic
mkdir -p ztree && for i in $(seq 1 40); do yes "line $i of a text that compresses well" | head -c 150000 > ztree/t$i.txt; done
head -c 500000 /dev/urandom > ztree/rand.bin
$VB ztree zp.bck > /dev/null 2>&1
$VB ztree z1.bck /DATA_FORMAT=COMPRESSED /VERIFY > z1.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "a compressed save failed: $(cat z1.log)"
$VB ztree z2.bck /DATA_FORMAT=COMPRESSED > /dev/null 2>&1
check '[ $(stat -c %s z1.bck) -lt $(( $(stat -c %s zp.bck) / 4 )) ]' "compressed $(stat -c %s z1.bck), plain $(stat -c %s zp.bck): it did not shrink"
check '[ $(stat -c %s z1.bck) = $(stat -c %s z2.bck) ]' "two compressed saves of one tree differ in size"
$VB z1.bck zout > /dev/null 2>&1
check '[ $? = 0 ] && diff -r ztree zout/ztree > /dev/null' "a compressed saveset does not restore the tree"
check '[ "$($VB z1.bck /LIST /FORMAT=LS)" = "$($VB zp.bck /LIST /FORMAT=LS)" ]' "compressed and plain list differently"
check '$VB z1.bck /EXTRACT=ztree/t7.txt | cmp -s - ztree/t7.txt && $VB z1.bck . /COMPARE > /dev/null 2>&1' "compressed: /EXTRACT or /COMPARE"
$VB ztree zbad.bck /DATA_FORMAT=SQUEEZED > zbad.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && [ ! -e zbad.bck ]' "/DATA_FORMAT=SQUEEZED accepted: $(cat zbad.log)"

#
#	11a. /PHYSICAL: an image file (anybody), loop devices (root, losetup, mkfs.ext4)
#
truncate -s 32M phys.img
head -c 3000000 /dev/urandom | dd of=phys.img bs=1M seek=7 conv=notrunc 2>/dev/null
printf 'a header at the start' | dd of=phys.img conv=notrunc 2>/dev/null
$VB phys.img phys.bck /PHYSICAL /VERIFY > phys.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && grep -q PHYSSUMM phys.log' "/PHYSICAL save of an image: $(cat phys.log)"
check '[ $(stat -c %s phys.bck) -lt 8000000 ]' "/PHYSICAL: the zeros took room ($(stat -c %s phys.bck) bytes)"
check '$VB phys.bck /LIST /FULL | grep -q "^Physical:"' "/PHYSICAL: the listing does not say so"
$VB phys.bck phys.out /PHYSICAL > physr.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && cmp -s phys.img phys.out' "/PHYSICAL restore into an image file: $(cat physr.log)"
$VB phys.bck physdir > /dev/null 2>&1
check 'cmp -s phys.img physdir/phys.img && [ $(du -k physdir/phys.img | cut -f1) -lt 8000 ]' "a /PHYSICAL saveset restored plainly is not the sparse image"
$VB phys.bck phys.out /PHYSICAL > physx.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q "OPENOUT.*errno: 17" physx.log' "/PHYSICAL restore over a file without /REPLACE: $(cat physx.log)"
$VB x.bck phys2.out /PHYSICAL > physn.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q PHYSNOTPHYS physn.log' "/PHYSICAL restore of a plain saveset: $(cat physn.log)"
$VB src phys3.bck /PHYSICAL > physd.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q PHYSNOTDEV physd.log' "/PHYSICAL of a directory: $(cat physd.log)"
$VB phys.img phys4.bck /PHYSICAL /SELECT=x > physq.log 2>&1
check '[ $? = 2 ] && grep -q CONFQUAL physq.log' "/PHYSICAL /SELECT accepted"
$VB phys.img physz.bck /PHYSICAL /DATA_FORMAT=COMPRESSED > /dev/null 2>&1 && $VB physz.bck physz.out /PHYSICAL > /dev/null 2>&1
check 'cmp -s phys.img physz.out' "/PHYSICAL compressed: not the same image"
[ -n "${VBKX:-}" ] && { $VBKX x phys.bck -C physvx > /dev/null 2>&1; check 'cmp -s phys.img physvx/phys.img' "vbkx: a /PHYSICAL saveset is not the image"; }

if [ $ROOT = 1 ] && command -v losetup > /dev/null 2>&1 && PATH=$PATH:/sbin:/usr/sbin command -v mkfs.ext4 > /dev/null 2>&1; then
	L1= L2= L3=
	#	udev looks at a device after every change of it, and holds it a moment: an umount then may fail - tried again
	settle () { command -v udevadm > /dev/null 2>&1 && udevadm settle 2>/dev/null; true; }
	umnt () { for i in 1 2 3 4 5; do settle; umount "$1" 2>/dev/null && return 0; mountpoint -q "$1" || return 0; sleep 1; done; umount -l "$1"; }
	freeloops () { for M in physmnt imgsrc imgdst; do mountpoint -q $M 2>/dev/null && umnt $M; done; for L in $L1 $L2 $L3; do losetup -d $L 2>/dev/null; done; }
	truncate -s 48M ploop.img && PATH=$PATH:/sbin:/usr/sbin mkfs.ext4 -q -F ploop.img
	head -c 64M /dev/urandom > pbig.img && cp pbig.img pbig.orig
	truncate -s 16M psmall.img
	L1=$(losetup -f --show ploop.img) && L2=$(losetup -f --show pbig.img) && L3=$(losetup -f --show psmall.img)
	settle
	if [ -n "$L3" ]; then
		mkdir -p physmnt
		mount $L1 physmnt && { $VB $L1 pl0.bck /PHYSICAL > pm.log 2>&1; l_rc=$?; check '[ $l_rc = 2 ] && grep -q PHYSMOUNTED pm.log' "a device mounted read-write was saved: $(cat pm.log)"; umnt physmnt; }
		$VB $L1 pl.bck /PHYSICAL /VERIFY > pl.log 2>&1
		l_rc=$?; check '[ $l_rc = 0 ]' "/PHYSICAL save of a loop device: $(cat pl.log)"
		$VB pl.bck pl.ref /PHYSICAL > /dev/null 2>&1
		$VB pl.bck $L2 /PHYSICAL > pr.log 2>&1
		l_rc=$?; check '[ $l_rc = 2 ] && grep -q PHYSREPLACE pr.log' "a device overwritten without /REPLACE: $(cat pr.log)"
		$VB pl.bck $L3 /PHYSICAL /REPLACE > ps.log 2>&1
		l_rc=$?; check '[ $l_rc = 2 ] && grep -q PHYSSMALL ps.log' "a smaller device written: $(cat ps.log)"
		$VB pl.bck $L2 /PHYSICAL /REPLACE < /dev/null > pw.log 2>&1
		l_rc=$?; check '[ $l_rc = 0 ] && grep -q PHYSLARGER pw.log && cmp -s -n 50331648 pl.ref $L2' "/PHYSICAL restore onto a device over garbage: the gaps are not zeros, $(cat pw.log)"
		check 'cmp -s -i 50331648:50331648 -n 16777216 pbig.orig $L2' "/PHYSICAL restore wrote beyond the size of the device saved"
		mount -o ro $L2 physmnt && { $VB pl.bck $L2 /PHYSICAL /REPLACE > pt.log 2>&1; check '[ $? = 2 ] && grep -q PHYSMOUNTED pt.log' "a mounted device was overwritten"; umnt physmnt; }

		#	/IMAGE: the ext4 volume of L1 saved from its mount point, made again on L2, the same tree, label and UUID
		mkdir -p imgsrc imgdst
		if mount $L1 imgsrc; then
			mkdir -p imgsrc/d/e && echo one > imgsrc/d/a && ln imgsrc/d/a imgsrc/d/b && head -c 200000 /dev/urandom > imgsrc/d/e/r
			truncate -s 5M imgsrc/sparse && ln -s d/a imgsrc/l && chmod 0750 imgsrc && chown 1:1 imgsrc
			$VB imgsrc img.bck /IMAGE > img.log 2>&1
			l_rc=$?; check '[ $l_rc = 0 ] && $VB img.bck /LIST /FULL | grep -q "^Kind"' "/IMAGE save of a mount point: $(cat img.log)"
			umnt imgsrc
			$VB img.bck $L2 /IMAGE /REPLACE < /dev/null > imgr.log 2>&1
			l_rc=$?; check '[ $l_rc = 0 ] && grep -q IMGSUMM imgr.log' "/IMAGE restore onto a device: $(cat imgr.log)"
			mount -o ro $L1 imgsrc && mount -o ro $L2 imgdst && {
				check 'diff -r --no-dereference imgsrc imgdst > /dev/null && [ "$(stat -c %A%U imgsrc)" = "$(stat -c %A%U imgdst)" ]' "/IMAGE: the volume made again differs"
				check '[ "$(stat -c %i imgdst/d/a)" = "$(stat -c %i imgdst/d/b)" ]' "/IMAGE: a hard link lost"
				umnt imgdst; }
			umnt imgsrc 2>/dev/null
			check '[ "$(python3 -c "import sys; f=open(sys.argv[1],\"rb\"); f.seek(1024); s=f.read(256); print(s[0x68:0x88].hex())" $L1)" = "$(python3 -c "import sys; f=open(sys.argv[1],\"rb\"); f.seek(1024); s=f.read(256); print(s[0x68:0x88].hex())" $L2)" ]' "/IMAGE: the UUID and label are not those of the volume saved"
			$VB src imgn.bck /IMAGE > imgn.log 2>&1
			l_rc=$?; check '[ $l_rc = 2 ] && grep -q IMGNOTVOL imgn.log' "/IMAGE of a directory that is not a mount point: $(cat imgn.log)"
			$VB pl.bck nothing.img /IMAGE > imgp.log 2>&1
			l_rc=$?; check '[ $l_rc = 2 ] && grep -q IMGNOTIMG imgp.log' "/IMAGE restore of a saveset not made so: $(cat imgp.log)"
		fi
	else
		echo "%VBACKUP-W-SMOKE, no loop devices to be had: /PHYSICAL on devices not checked"
	fi
	freeloops
fi

#
#	11b. /ORIGINAL - back where the files came from; /DELETE - after /VERIFY, nothing changed
#
mkdir -p orig/one/sub orig/two && echo 1 > orig/one/a && echo 2 > orig/one/sub/b && echo 3 > orig/two/c
$VB orig/one,orig/two og.bck > /dev/null 2>&1
rm -rf orig/one orig/two
$VB og.bck /ORIGINAL > og.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ "$(cat orig/one/sub/b)" = 2 ] && [ "$(cat orig/two/c)" = 3 ] && [ "$(grep -c ORIGTARGET og.log)" = 2 ]' "/ORIGINAL, two bases: $(cat og.log)"
$VB og.bck ogout /ORIGINAL > ogo.log 2>&1
check '[ $? = 2 ] && grep -q QUALUSE ogo.log' "/ORIGINAL with an output accepted"
$VB orig/one dl0.bck /DELETE > dl0.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q QUALUSE dl0.log && [ -e orig/one/a ]' "/DELETE without /VERIFY: $(cat dl0.log)"
$VB orig/one dl.bck /VERIFY /DELETE > dl.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ ! -e orig/one/a ] && [ ! -e orig/one/sub/b ] && [ -d orig/one/sub ]' "/DELETE: the files saved and verified are not gone, $(cat dl.log)"
$VB dl.bck /ORIGINAL > /dev/null 2>&1
check '[ "$(cat orig/one/a)" = 1 ]' "after /DELETE the files do not come back with /ORIGINAL"
$VB orig/two - /VERIFY /DELETE > /dev/null 2> dlt.log; true
check '[ -e orig/two/c ] && grep -q "QUALUSE.*VERIFY" dlt.log' "/DELETE with the standard output (nothing to verify against) not refused: $(cat dlt.log)"
check '[ "$($VB x.bck /LIST /FORMAT=LS /SELECT=tree/a.txt 2> /dev/null | wc -l)" = 1 ]' "/LIST /SELECT listed other than the file chosen"

#
#	12. VBKX, the stand-alone extractor
#
VX=${VBKX:-}
if [ -n "$VX" ]; then
	$VX l x.bck > vx.lst 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && grep -q " tree/a.txt$" vx.lst && grep -q " tree/link -> a.txt$" vx.lst' "vbkx l: $(head -3 vx.lst)"
	#	Against what VBACKUP restores from it: the tree has been changed since x.bck was made
	$VB x.bck vref > /dev/null 2>&1
	$VX x x.bck -C vx > vx.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && same_tree vref/tree vx/tree' "vbkx x: the tree differs, $(cat vx.log)"
	check '[ "$(stat -c %i vx/tree/a.txt)" = "$(stat -c %i vx/tree/sub/hard)" ] && [ "$(du -k vx/tree/sparse | cut -f1)" -lt 1000 ]' "vbkx x: hard link or holes lost"
	$VX x x.bck -C vx > vx2.log 2>&1
	l_rc=$?; check '[ $l_rc = 1 ] && grep -q "exists, not extracted" vx2.log' "vbkx x over files that are there: $(head -2 vx2.log)"
	check '$VX p x.bck tree/sub/rand.bin | cmp -s - vref/tree/sub/rand.bin && $VX p x.bck tree/sparse | cmp -s - vref/tree/sparse' "vbkx p: the data differs"
	check '$VX p x.bck tree/sub/hard | cmp -s - vref/tree/a.txt' "vbkx p of a further name of a file: not its data"
	$VX x x.bck -C vn tree/sub/hard > vn.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && cmp -s vn/tree/sub/hard vref/tree/a.txt && [ ! -e vn/tree/a.txt ]' "vbkx x of a further name alone: $(cat vn.log)"
	$VX x z1.bck -C vz > /dev/null 2>&1
	check '[ $? = 0 ] && diff -r ztree vz/ztree > /dev/null && $VX t z1.bck > /dev/null 2>&1' "vbkx on a compressed saveset"
	$VX t x.bck > vt.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && grep -q "all checksums match" vt.log' "vbkx t: $(cat vt.log)"
	mkdir -p evil/vx
	$VX x evil.bck -C evil/vx > vevil.log 2>&1
	l_rc=$?; check '[ $l_rc = 1 ] && [ ! -e evil/evil ] && [ ! -e /tmp/vbackup-evil ] && [ ! -e evil/escape ]' "vbkx: a forged saveset wrote outside, $(cat vevil.log)"
	$VX p x.bck tree/none > /dev/null 2>&1
	check '[ $? = 2 ]' "vbkx p of a name not there: completion code"

	#	Every block lost in turn: by name, the file asked for, or nothing - never the next one
	#	(the 13 bytes more put a FILE record first in a block: as plain "file N" the layout never does)
	mkdir -p tiny/t && for i in $(seq 100 199); do echo "file $i xxxxxxxxxxxx" > tiny/t/f$i; done
	$VB tiny/t tiny.bck /BLOCK_SIZE=8192 /GROUP_SIZE=0 > /dev/null 2>&1
	N=$(( $(stat -c %s tiny.bck) / 8192 ))
	B=1
	WRONG=0
	while [ $B -lt $((N - 1)) ]; do
		cp tiny.bck tinyd.bck
		dd if=/dev/zero of=tinyd.bck bs=8192 seek=$B count=1 conv=notrunc 2>/dev/null
		for I in $(seq 100 199); do
			$VX p tinyd.bck t/f$I > tp.out 2> tp.log
			if [ -s tp.out ] && ! cmp -s tp.out tiny/t/f$I && ! grep -q "f$I - is incomplete" tp.log; then
				WRONG=$((WRONG + 1))
			fi
		done
		B=$((B + 1))
	done
	check '[ $WRONG = 0 ]' "vbkx p after a lost block: the data of another file, $WRONG times"

	#	A saveset cut down to its VHDR: nothing to read is not "all files read"
	head -c 65536 x.bck > vhdronly.bck
	$VX t vhdronly.bck > vh.log 2>&1
	l_rc=$?; check '[ $l_rc = 1 ] && grep -q "ends before its catalog" vh.log' "vbkx t of a saveset cut down to its VHDR: $(tail -1 vh.log)"

fi

#
#	13. The completion codes of the command line
#
$VB > /dev/null 2>&1
check '[ $? = 0 ]' "no parameters: the summary, completion code 0"
$VB src/tree x2.bck /BLOCK_SIZE=1000 > bs.log 2>&1
check '[ $? = 2 ] && grep -q IVQUAL bs.log' "/BLOCK_SIZE=1000 accepted"

#	X.01-26: the numbers parsed by $SCAN_FAO - a user ID that wrapped to root and a junk suffix refused with the
#	column (BADNUM); a junk variable of the environment warned of, the default taken, the save done; /GROUP_SIZE
#	is CLI$K_NUM, octal to the CLI: 010 is 8, as before
$VB src/tree x3.bck /BY_OWNER=4294967296 > bn.log 2>&1
check '[ $? = 2 ] && grep -q "IVQUAL, Value: 4294967296, Qualifier: /BY_OWNER" bn.log && grep -q "BADNUM, Column: 1 - the number is out of range" bn.log && [ ! -e x3.bck ]' "/BY_OWNER=4294967296 not refused at column 1: $(cat bn.log)"
$VB src/tree x6.bck /GROUP_SIZE=010 > bn.log 2>&1
l_rc=$?; $VB x6.bck /LIST > x6.lst 2>&1
check '[ $l_rc = 0 ] && grep -q "^Group size: *8$" x6.lst' "/GROUP_SIZE=010 is not 8 any more: $(cat bn.log; grep -i group x6.lst)"
rm -f x6.bck*
$VB src/tree x4.bck /VOLUME_SIZE=4GX > bn.log 2>&1
check '[ $? = 2 ] && grep -q "BADNUM, Column: 2 - junk after the value" bn.log' "/VOLUME_SIZE=4GX not refused at column 2: $(cat bn.log)"
VBACKUP_PREFETCH=4x $VB src/tree x5.bck > bn.log 2>&1
check '[ $? = 0 ] && grep -q "VBACKUP_PREFETCH=\"4x\": column 2" bn.log && [ -s x5.bck ]' "VBACKUP_PREFETCH=4x: no warning, or no save: $(cat bn.log)"
rm -f x5.bck

#	The words of the command: a third parameter, qualifiers glued to one, wildcards, .sav
$VB src/tree w1.sav .log > w1.log 2>&1
check '[ $? = 2 ] && grep -q MAXPARM w1.log && [ ! -e w1.sav ]' "a third parameter (.log for /LOG) was not refused"
$VB 'src/tree/.../*.txt' w2.sav/sav/log > w2.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && grep -q GLUED w2.log && grep -q SAVESUMM w2.log && [ -s w2.sav ]' "w2.sav/sav/log: the glued qualifiers not taken: $(head -2 w2.log)"
$VB w2.sav /LIST /FORMAT=LS > w2.lst 2> /dev/null
check 'grep -q "\.txt$" w2.lst && [ -z "$(grep "^-" w2.lst | grep -v "\.txt$")" ]' "a pattern saved more than its files: $(grep "^-" w2.lst | grep -v "\.txt$" | head -2)"
#	A name in an existing directory whose last part looks like a qualifier: a name (X01-15 took "/full" for /FULL)
rm -rf $S/wout; mkdir -p $S/wout
$VB w2.sav $S/wout/full > wfull.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ -d $S/wout/full ] && ! grep -q GLUED wfull.log' "an output .../full in an existing directory taken for /FULL: $(head -2 wfull.log)"
#	Qualifiers glued to one another and to nothing: /LIST/FULL is a listing (X01-12 restored into /LIST)
$VB w2.sav /LIST/FULL > w2f.lst 2> w2f.log
l_rc=$?; check '[ $l_rc = 0 ] && grep -q "^Listing of save set" w2f.lst && ! grep -q "STARTED" w2f.log && [ ! -d /LIST/src ]' "/LIST/FULL glued: not a listing: $(head -2 w2f.log)"
mkdir -p wsav/sav && echo x > wsav/sav/f
$VB wsav/sav w3.bck > w3.log 2>&1
check '[ $? = 0 ] && ! grep -q GLUED w3.log' "a directory named sav taken for /SAVE_SET"
rm -rf wcp; $VB 'src/tree/.../*.txt' wcp > wcp.log 2>&1 && $VB 'src/tree/.../*.txt' src/tree/wcp2 > wcp2.log 2>&1
check '[ -z "$(find src/tree/wcp2 -path "*wcp2/*wcp2*" 2>/dev/null)" ] && [ -n "$(find wcp -name "*.txt")" ]' "a copy with a pattern copied into itself"
rm -rf src/tree/wcp2

#
#	14. /ENCRYPT (format.md 6.10): the passphrase from a key file
#
VBACKUP_KDFITER=1000
export VBACKUP_KDFITER
rm -rf etree; mkdir -p etree/sub/deeper
echo "секрет-имя" > "etree/sub/plaintext-marker-name.txt"; seq 1 20000 > etree/sub/deeper/numbers.txt
head -c 1500000 /dev/urandom > etree/random.bin; ln -s sub/deeper/numbers.txt etree/link
printf 'correct horse battery staple\n' > key && chmod 600 key
printf 'Correct horse battery staple\r\n' > bad && chmod 600 bad
$VB etree e1.bck /ENCRYPT /KEY_FILE=key /VERIFY /LOG > e1.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && grep -q ENCRYPTED e1.log && grep -q VERIFYING e1.log' "an encrypted save /VERIFY: $(grep -- -E- e1.log | head -2)"
check '! grep -q "plaintext-marker-name" e1.bck && ! grep -q "numbers.txt" e1.bck && ! grep -q "correct horse" e1.bck && ! grep -q "$(hostname)" e1.bck' "names, the host or the passphrase are in the clear in an encrypted saveset"
$VB e1.bck /LIST /KEY_FILE=key > e1.lst 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && grep -q "^Encryption: .*1000 iterations" e1.lst' "the listing of an encrypted saveset: $(head -2 e1.lst)"
check '[ "$($VB e1.bck /LIST /FORMAT=LS /KEY_FILE=key 2>/dev/null)" = "$($VB etree eplain.bck /REPLACE > /dev/null 2>&1; $VB eplain.bck /LIST /FORMAT=LS 2>/dev/null)" ]' "an encrypted saveset lists other than a plain one of the same tree"
rm -rf eo; $VB e1.bck eo /KEY_FILE=key > eo.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && diff -r --no-dereference etree eo/etree > /dev/null' "an encrypted saveset restored: $(head -2 eo.log)"
VBACKUP_KEY_FILE=$S/key $VB e1.bck /COMPARE > ec.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ]' "an encrypted saveset compared through VBACKUP_KEY_FILE: $(head -2 ec.log)"
rm -rf ew; $VB e1.bck ew /KEY_FILE=bad > ew.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q WRONGKEY ew.log && [ -z "$(ls -A ew 2>/dev/null)" ]' "a wrong passphrase: $(head -2 ew.log)"
$VB e1.bck /LIST < /dev/null > en.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q NOKEY en.log' "no key and no terminal: $(head -1 en.log)"
chmod 644 bad; $VB e1.bck /LIST /KEY_FILE=bad > em.log 2>&1
check '[ $? = 2 ] && grep -q "KEYFILE.*chmod 600" em.log' "a key file others may read was taken"
$VB e1.bck /LIST /ENCRYPT /KEY_FILE=key > eq.log 2>&1
check '[ $? = 2 ] && grep -q QUALUSE eq.log' "/ENCRYPT on a listing accepted"
$VB etree e2.bck /ENCRYPT /KEY_FILE=key /DATA_FORMAT=COMPRESSED /BLOCK_SIZE=16384 /VOLUME_SIZE=600000 > e2.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ -e e2.bck.002 ]' "an encrypted compressed save on volumes: $(head -2 e2.log)"
rm -rf e2o; VBACKUP_KEY_FILE=$S/key $VB e2.bck e2o > e2o.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && diff -r --no-dereference etree e2o/etree > /dev/null' "encrypted volumes restored: $(head -2 e2o.log)"

#	Damage: one block zapped and one forged with a right CRC, in other groups - both rebuilt
python3 - e2.bck 16384 << 'PYEOF'
import sys, zlib
f, B = sys.argv[1], int(sys.argv[2])
d = bytearray(open(f, "rb").read())
d[3 * B:4 * B] = bytes(B)
b = 14 * B
d[b + 64 + 200] ^= 0x20
h = bytearray(d[b:b + 64]); h[60:64] = bytes(4)
c = zlib.crc32(bytes(h) + bytes(d[b + 64:b + B])) & 0xffffffff
d[b + 60:b + 64] = c.to_bytes(4, "little")
open(f, "wb").write(d)
PYEOF
rm -rf e2d; VBACKUP_KEY_FILE=$S/key $VB e2.bck e2d > e2d.log 2>&1
#	A warning: the saveset was changed by somebody, though nothing of it is lost
l_rc=$?; check '[ $l_rc = 1 ] && grep -q BLKFORGED e2d.log && [ "$(grep -c BLKFIXED e2d.log)" = 2 ] && diff -r --no-dereference etree e2d/etree > /dev/null' "a forged and a zapped block: $(grep -- '-[EW]-' e2d.log | head -3)"


#
#	15. A saveset through a pipe: "-" as the input, read once, forward only
#
$VB etree - > pipe.bck 2> pipe.log
l_rc=$?; check '[ $l_rc = 0 ] && [ -s pipe.bck ]' "a save to the standard output: $(head -2 pipe.log)"
rm -rf po; cat pipe.bck | $VB - po > po.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && diff -r --no-dereference etree po/etree > /dev/null && ! grep -q -- "-W-" po.log' "a restore from a pipe: $(grep -- '-[EW]-' po.log | head -2)"
check '[ "$(cat pipe.bck | $VB - /LIST /FORMAT=LS 2>/dev/null)" = "$($VB pipe.bck /LIST /FORMAT=LS 2>/dev/null)" ]' "a listing from a pipe differs from the listing of the file"
cat pipe.bck | $VB - pe.out /EXTRACT=etree/sub/deeper/numbers.txt > pe.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && cmp -s pe.out etree/sub/deeper/numbers.txt' "/EXTRACT from a pipe: $(head -2 pe.log)"
$VB etree - /ENCRYPT /KEY_FILE=key /DATA_FORMAT=COMPRESSED 2> /dev/null > pipee.bck
rm -rf poe; cat pipee.bck | $VB - poe /KEY_FILE=key > poe.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && diff -r --no-dereference etree poe/etree > /dev/null' "an encrypted compressed saveset through a pipe: $(head -2 poe.log)"
check 'cat pipee.bck | $VB - /LIST /FULL /KEY_FILE=key 2> /dev/null | grep -q "^Node name:"' "an encrypted pipe: the full SUMMARY not taken from the stream"
python3 -c "import sys; d=bytearray(open('pipe.bck','rb').read()); B=65536; d[2*B:3*B]=bytes(B); open('pipez.bck','wb').write(d)"
rm -rf pz; cat pipez.bck | $VB - pz > pz.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && grep -q BLKFIXED pz.log && diff -r --no-dereference etree pz/etree > /dev/null' "a bad block in a pipe not repaired: $(grep -- '-[EW]-' pz.log | head -2)"
rm -rf pc; head -c 300000 pipe.bck | $VB - pc > pc.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q NOTRAILER pc.log' "a pipe cut short not reported: $(tail -2 pc.log)"
#	Volumes through a pipe, back to back; a saveset copied block for block - the same bytes, no key needed
rm -rf pmv; $VB etree - /VOLUME_SIZE=600000 /BLOCK_SIZE=16384 2> /dev/null | $VB - pmv > pmv.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && diff -r --no-dereference etree pmv/etree > /dev/null' "volumes through a pipe: $(grep -- '-[EW]-' pmv.log | head -2)"
rm -f xs.bck* xd.bck*
$VB etree xs.bck /VOLUME_SIZE=600000 /BLOCK_SIZE=16384 /DATA_FORMAT=COMPRESSED /ENCRYPT /KEY_FILE=key > /dev/null 2>&1
$VB xs.bck - 2> /dev/null | $VB - xd.bck > xd.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ -e xs.bck.002 ] && cmp -s xs.bck xd.bck && cmp -s xs.bck.002 xd.bck.002 && grep -q "XFRSUMM.*Bad: 0" xd.log' "a saveset through a pipe into its volume files, not the same bytes: $(tail -2 xd.log)"
python3 -c "import sys; d=bytearray(open('xs.bck','rb').read()); d[3*16384+99]^=1; open('xb.bck','wb').write(d)"; cp xs.bck.002 xb.bck.002; cp xs.bck.003 xb.bck.003 2>/dev/null; cp xs.bck.004 xb.bck.004 2>/dev/null; cp xs.bck.005 xb.bck.005 2>/dev/null
rm -f xbd.bck*; $VB xb.bck xbd.bck > xbd.log 2>&1
l_rc=$?; check '[ $l_rc = 1 ] && grep -q BLKCOPIED xbd.log && cmp -s xb.bck xbd.bck' "a bad block not copied as it is, or not said: $(tail -2 xbd.log)"
$VB nosuch-input nosuch.bck > nsi.log 2>&1
check '[ $? = 2 ] && grep -q OPENIN nsi.log && [ ! -e nosuch.bck ]' "a save of what is not there made a saveset"

#	node::file, through a stand-in for ssh that runs the command here with this vbackup
mkdir -p rshbin && ln -sf "$VB" rshbin/vbackup
printf '#!/bin/sh\nshift\nPATH=%s:$PATH exec sh -c "$1"\n' "$S/rshbin" > fakessh && chmod +x fakessh
rm -rf remote && mkdir remote
VBACKUP_RSH=$S/fakessh $VB etree "node::$S/remote/r.bck" /VOLUME_SIZE=600000 /BLOCK_SIZE=16384 /VERIFY > rsh.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ -e remote/r.bck.002 ] && grep -q "CMPSUMM.*Differences: 0" rsh.log' "a save to node::file /VERIFY: $(grep -- '-[EW]-' rsh.log | head -2)"
rm -rf rsho; VBACKUP_RSH=$S/fakessh $VB "node::$S/remote/r.bck" rsho > rsho.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && diff -r --no-dereference etree rsho/etree > /dev/null' "a restore from node::file: $(grep -- '-[EW]-' rsho.log | head -2)"
VBACKUP_RSH=$S/fakessh $VB "node::$S/remote/nosuch.bck" /LIST > rshn.log 2>&1
check '[ $? = 2 ] && grep -q REMOTEERR rshn.log' "a saveset not there on the node: not reported"
if [ -n "$VBKX" ]; then
	rm -rf pvx; cat pipe.bck | $VBKX x - -C pvx > pvx.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && diff -r --no-dereference etree pvx/etree > /dev/null' "vbkx x - from a pipe: $(head -2 pvx.log)"
	cat pipe.bck | $VBKX l - > pvl.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ]' "vbkx l - from a pipe: $(tail -1 pvl.log)"
fi

if [ -n "$VBKX" ]; then
	rm -rf ex; $VBKX x e1.bck -C ex -k key > ex.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && diff -r --no-dereference etree ex/etree > /dev/null' "vbkx -k: $(head -2 ex.log)"
	$VBKX t e2.bck -k bad > exb.log 2>&1 || true
	chmod 600 bad; $VBKX t e2.bck -k bad > exb.log 2>&1
	l_rc=$?; check '[ $l_rc = 2 ] && grep -q "does not open" exb.log' "vbkx with a wrong passphrase: $(head -1 exb.log)"
	VBACKUP_KEY_FILE=$S/key $VBKX t e2.bck > ext.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && grep -q "Block: .* - is not what was written" ext.log' "vbkx t of the forged saveset: $(head -2 ext.log)"
fi

#
#	16. /PARITY (format.md 4.1): three parity blocks a group - three bad blocks of
#	one group rebuilt, four lost; version 2, refused by name where it is not meant
#
$VB src/tree par3.bck /BLOCK_SIZE=8192 /GROUP_SIZE=4 /PARITY=3 > par3.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ "$(od -An -tu2 -j6 -N2 par3.bck | tr -d " ")" = 2 ]' "/PARITY=3: no saveset of version 2: $(head -2 par3.log)"
$VB par3.bck /LIST > par3.lst 2>&1
check 'grep -q "^Parity:            3 blocks a group" par3.lst' "/PARITY=3: the listing does not say it"
python3 -c "
import sys; d=bytearray(open('par3.bck','rb').read())
for k in (8, 9, 10): d[k*8192+100]^=0x55
open('par3z.bck','wb').write(d)
d[11*8192+100]^=0x55
open('par4z.bck','wb').write(d)"
rm -rf par3r; $VB par3z.bck par3r > par3r.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ "$(grep -c BLKFIXED par3r.log)" = 3 ] && [ "$(state src/tree)" = "$(state par3r/tree)" ]' "/PARITY=3, three bad in a group: not rebuilt: $(grep -v BLKFIXED par3r.log | head -2)"
rm -rf par4r; $VB par4z.bck par4r > par4r.log 2>&1
check '[ $? != 0 ] && [ "$(grep -c BLKLOST par4r.log)" = 4 ]' "/PARITY=3, four bad in a group: not said lost"
$VB par3.bck par3t.bck > par3t.log 2>&1
check '[ $? = 0 ] && cmp -s par3.bck par3t.bck' "/PARITY=3: /TRANSFER is not byte for byte"
$VB src/tree par1.bck /PARITY=1 > par1.log 2>&1
check '[ "$(od -An -tu2 -j6 -N2 par1.bck | tr -d " ")" = 1 ]' "/PARITY=1 is not a saveset of version 1"
$VB src/tree parx.bck /GROUP_SIZE=0 /PARITY=2 > parx.log 2>&1
check '[ $? = 2 ] && grep -q "QUALUSE, Qualifier: /PARITY" parx.log && [ ! -e parx.bck ]' "/PARITY=2 /GROUP_SIZE=0 not refused"
$VB src/tree parx.bck /PARITY=9 > parx.log 2>&1
check '[ $? = 2 ] && grep -q "IVQUAL, Value: 9, Qualifier: /PARITY" parx.log' "/PARITY=9 not refused"
if [ -n "$VBKX" ]; then
	rm -rf par3x; $VBKX x par3z.bck -C par3x > par3x.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && cmp -s src/tree/big.bin par3x/tree/big.bin && cmp -s src/tree/sub/rand.bin par3x/tree/sub/rand.bin' "vbkx, /PARITY=3, three bad in a group: $(head -2 par3x.log)"
fi

#
#	17. /LEVEL (format.md 6.7): LZ4, Deflate, LZMA - each saved, listed,
#	restored the same, compared, verified; then the day it is needed: a
#	block of compressed data changed and its CRC made right again, so that
#	no repair sees it - the file must be said damaged, never given wrong
#
for L in 1 2 5 6 9; do
	$VB src/tree lv$L.bck /LEVEL=$L /VERIFY /BLOCK_SIZE=8192 > lv$L.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && grep -q "Differences: 0" lv$L.log' "/LEVEL=$L: the save or its /VERIFY: $(grep -E -- '-[EFW]-' lv$L.log | head -2)"
	rm -rf lv$L.r; $VB lv$L.bck lv$L.r > lv$L.r.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && same_tree src/tree lv$L.r/tree' "/LEVEL=$L: not restored the same: $(grep -E -- '-[EFW]-' lv$L.r.log | head -2)"
	$VB lv$L.bck src /COMPARE > lv$L.c.log 2>&1
	check 'grep -q "Differences: 0" lv$L.c.log' "/LEVEL=$L: /COMPARE: $(grep -E -- '-[EFW]-' lv$L.c.log | head -2)"
done
check '$VB lv2.bck /LIST | grep -q "Data format:       compressed (Deflate)" && $VB lv9.bck /LIST | grep -q "Data format:       compressed (LZMA)" \
	&& $VB lv1.bck /LIST | grep -q "Data format:       compressed (LZ4)"' "/LIST does not name the codec"
mkdir -p lvtext && seq 1 400000 | sed 's/$/ a line of text that compresses/' > lvtext/t.txt
for L in 1 5 9; do $VB lvtext lvt$L.bck /LEVEL=$L /BLOCK_SIZE=8192 > /dev/null 2>&1; done
check '[ $(stat -c %s lvt9.bck) -lt $(stat -c %s lvt5.bck) ] && [ $(stat -c %s lvt5.bck) -lt $(stat -c %s lvt1.bck) ]' \
	"text: /LEVEL=9 < 5 < 1 does not hold: $(stat -c %s lvt1.bck lvt5.bck lvt9.bck | tr '\n' ' ')"
$VB src/tree lvx.bck /LEVEL=10 > lvx.log 2>&1
check '[ $? = 2 ] && grep -q "IVQUAL, Value: 10, Qualifier: /LEVEL" lvx.log' "/LEVEL=10 not refused"
$VB src/tree lvx.bck /LEVEL=6 /DATA_FORMAT=UNCOMPRESSED > lvx.log 2>&1
check '[ $? = 2 ] && grep -q "CONFQUAL" lvx.log' "/LEVEL with /DATA_FORMAT=UNCOMPRESSED not refused"

for L in 2 6; do
	$VB src/tree lvf$L.bck /LEVEL=$L /BLOCK_SIZE=16384 /GROUP_SIZE=0 > /dev/null 2>&1
	python3 - lvf$L.bck <<'PYEOF'
import sys, zlib, struct
p = sys.argv[1]; d = bytearray(open(p, 'rb').read()); B = struct.unpack_from('<I', d, 8)[0]
# Every third block from the second on: an octet of its payload changed, the CRC made right again
for blk in range(2, len(d) // B - 2, 3):
	o = blk * B
	d[o + 64 + 300] ^= 0x5A
	struct.pack_into('<I', d, o + 60, 0)
	struct.pack_into('<I', d, o + 60, zlib.crc32(bytes(d[o:o + B])))
open(p, 'wb').write(d)
PYEOF
	for R in vbackup vbkx; do
		rm -rf lvf$L.$R
		if [ $R = vbackup ]; then $VB lvf$L.bck lvf$L.$R > lvf$L.$R.log 2>&1; else [ -n "$VBKX" ] || continue; $VBKX x lvf$L.bck -C lvf$L.$R > lvf$L.$R.log 2>&1; fi
		RC=$?
		check 'python3 - src/tree lvf$L.$R/tree lvf$L.$R.log <<PYEOF
import os, sys
src, out, log = sys.argv[1], sys.argv[2], open(sys.argv[3], errors="replace").read()
said = 0; bad = []
for root, ds, fs in os.walk(src):
	for f in fs:
		p = os.path.join(root, f); rel = os.path.relpath(p, src); o = os.path.join(out, rel)
		if os.path.islink(p) or not os.path.isfile(p) or not os.path.exists(o):
			continue
		if rel in log:
			said += 1
			continue
		if open(p, "rb").read() != open(o, "rb").read():
			bad.append(rel)
sys.exit(1 if bad or not said else 0)
PYEOF' "/LEVEL=$L, forged blocks, $R: a file given wrong without a word, or nothing said (rc $RC): $(grep -E -- '-[EFW]-|File:' lvf$L.$R.log | head -3)"
	done
done


#
#	18. SOLID (format.md 6.12): the small files of a compressed save in
#	groups - version 3, smaller, the same tree back, each member reached
#	by the catalog; /NOSOLID and an uncompressed save as before (version 1)
#
mkdir -p sol/t/a sol/t/b/c
for i in $(seq 1 30); do seq $i 400 | sed "s/$/ line $i of a small file/" > sol/t/a/f$i.txt; done
for i in $(seq 1 30); do seq $i 300 | sed "s/$/ another line $i/" > sol/t/b/c/g$i.txt; done
head -c 2000000 /dev/urandom > sol/t/b/big.bin
: > sol/t/empty
truncate -s 200K sol/t/sparse && printf 'in the middle' | dd of=sol/t/sparse bs=1 seek=100000 conv=notrunc 2> /dev/null
ln -s a/f1.txt sol/t/link
ln sol/t/a/f2.txt sol/t/b/hard
$VB sol/t sol6.bck /LEVEL=6 > sol6.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ "$(od -An -tu2 -j6 -N2 sol6.bck | tr -d " ")" = 3 ]' "/LEVEL=6: not version 3: $(od -An -tu2 -j6 -N2 sol6.bck) $(grep -E -- '-[EFW]-' sol6.log | head -2)"
$VB sol/t soln.bck /LEVEL=6 /NOSOLID > /dev/null 2>&1
$VB sol/t solu.bck /SOLID > /dev/null 2>&1
check '[ "$(od -An -tu2 -j6 -N2 soln.bck | tr -d " ")" = 1 ] && [ "$(od -An -tu2 -j6 -N2 solu.bck | tr -d " ")" = 1 ]' "/NOSOLID, or /SOLID uncompressed: not version 1"
$VB sol/t solp.bck /LEVEL=1 /PARITY=2 > /dev/null 2>&1
check '[ "$(od -An -tu2 -j6 -N2 solp.bck | tr -d " ")" = 3 ]' "/LEVEL=1 /PARITY=2: not version 3"
#	The small files alone, small blocks: the gain is not lost in the rounding of a big random file to blocks
$VB sol/t/a solsa.bck /LEVEL=6 /BLOCK_SIZE=8192 > /dev/null 2>&1
$VB sol/t/a solna.bck /LEVEL=6 /BLOCK_SIZE=8192 /NOSOLID > /dev/null 2>&1
check '[ $(stat -c %s solsa.bck) -lt $(stat -c %s solna.bck) ]' "SOLID not smaller than /NOSOLID: $(stat -c %s solsa.bck solna.bck | tr '\n' ' ')"
for B in sol6 solp; do
	rm -rf $B.r; $VB $B.bck $B.r > $B.r.log 2>&1
	check '[ $? = 0 ] && same_tree sol/t $B.r/t && [ "$(stat -c %i $B.r/t/a/f2.txt)" = "$(stat -c %i $B.r/t/b/hard)" ] && [ "$(readlink $B.r/t/link)" = a/f1.txt ]' \
		"$B: not restored the same: $(grep -E -- '-[EFW]-' $B.r.log | head -2)"
	$VB $B.bck sol /COMPARE > $B.c.log 2>&1
	check 'grep -q "Differences: 0" $B.c.log' "$B: /COMPARE: $(grep -E -- '-[EFW]-' $B.c.log | head -2)"
done
check '[ "$($VB sol6.bck /LIST /FORMAT=LS 2>&1 | grep -v Saveset)" = "$($VB soln.bck /LIST /FORMAT=LS 2>&1 | grep -v Saveset)" ]' "SOLID: the listing differs from /NOSOLID"
$VB sol6.bck /EXTRACT=t/a/f17.txt sol17.out > /dev/null 2>&1
check 'cmp -s sol17.out sol/t/a/f17.txt' "SOLID: /EXTRACT of a member not the first of its group: differs"
$VB sol6.bck /EXTRACT=t/sparse solsp.out > /dev/null 2>&1
check 'cmp -s solsp.out sol/t/sparse' "SOLID: /EXTRACT of a sparse member: differs"
rm -rf sols.r; $VB sol6.bck sols.r '/SELECT=t/b/c/g2*.txt' > sols.log 2>&1
l_rc=$?; check '[ $l_rc = 0 ] && [ $(find sols.r -type f | wc -l) = 11 ] && cmp -s sols.r/t/b/c/g25.txt sol/t/b/c/g25.txt' "SOLID: /SELECT of members: $(find sols.r -type f | wc -l) files, $(grep -E -- '-[EFW]-' sols.log | head -2)"
if [ -n "$VBKX" ]; then
	check '$VBKX p sol6.bck t/b/c/g30.txt | cmp -s - sol/t/b/c/g30.txt' "SOLID: vbkx p of a member: differs"
	rm -rf solx.r; $VBKX x sol6.bck -C solx.r > solx.log 2>&1
	l_rc=$?; check '[ $l_rc = 0 ] && same_tree sol/t solx.r/t' "SOLID: vbkx x: not the same tree: $(head -2 solx.log)"
fi

#	The day it is needed: one SOLID lost - no parity, an octet changed - its members said, every other file whole
mkdir -p solf/a && for i in $(seq 1 60); do head -c 15000 /dev/urandom | base64 > solf/a/r$i.txt; done
$VB solf/a solf.bck /LEVEL=6 /GROUP_SIZE=0 /BLOCK_SIZE=8192 > /dev/null 2>&1
python3 - solf.bck <<'PYEOF'
import sys
p = sys.argv[1]; d = bytearray(open(p, 'rb').read())
d[20 * 8192 + 64 + 100] ^= 0x5A
open(p, 'wb').write(d)
PYEOF
rm -rf solf.r; $VB solf.bck solf.r > solf.log 2>&1
RC=$?
check '[ $RC = 2 ] && [ $(grep -c FILLOST solf.log) -gt 1 ] && python3 - solf/a solf.r/a solf.log <<PYEOF
import os, sys
src, out, log = sys.argv[1], sys.argv[2], open(sys.argv[3], errors="replace").read()
for root, ds, fs in os.walk(src):
	for f in fs:
		p = os.path.join(root, f); rel = os.path.relpath(p, src); o = os.path.join(out, rel)
		if os.path.islink(p):
			continue
		if os.path.exists(o) and open(p, "rb").read() == open(o, "rb").read():
			continue
		if ("/" + rel) not in log:
			sys.exit(1)
PYEOF' "SOLID lost: a file missing or wrong without a word (rc $RC): $(grep -E -- '-[EFW]-' solf.log | head -3)"

#
#	19. Nothing left out without a word (X01-22): the SOLID records of a
#	saveset made version 1 are records it does not know - the files in
#	them are named by restore (NOTINSTREAM), /COMPARE and vbkx; and a
#	SOLID cut by a lost block gives back the files before the damage
#
python3 - sol6.bck solv1.bck <<'PYEOF'
import sys, zlib, struct
d = bytearray(open(sys.argv[1], 'rb').read()); B = struct.unpack_from('<I', d, 8)[0]
for o in range(0, len(d), B):
	if d[o:o + 4] == b'VBKB':
		struct.pack_into('<H', d, o + 6, 1); struct.pack_into('<I', d, o + 60, 0)
		struct.pack_into('<I', d, o + 60, zlib.crc32(bytes(d[o:o + B])))
open(sys.argv[2], 'wb').write(d)
PYEOF
rm -rf solv1.r; $VB solv1.bck solv1.r > solv1.log 2>&1
l_rc=$?; check '[ $l_rc = 2 ] && grep -q "NOTINSTREAM, File: solv1.r/t/a/f17.txt" solv1.log && ! grep -q FILLOST solv1.log' "the files of an unknown record not named: $(grep -E -- '-[EFW]-' solv1.log | head -2)"
$VB solv1.bck sol /COMPARE > solv1.c.log 2>&1
l_rc=$?; check '[ $l_rc != 0 ] && grep -q "COMPARERR, File: sol/t/a/f17.txt - not compared: the catalog has it" solv1.c.log' "/COMPARE: the files of an unknown record not counted: $(tail -2 solv1.c.log)"
if [ -n "$VBKX" ]; then
	rm -rf solv1.x; $VBKX x solv1.bck -C solv1.x > solv1.x.log 2>&1
	l_rc=$?; check '[ $l_rc = 1 ] && grep -q "File: t/a/f17.txt - not extracted: the catalog has it" solv1.x.log' "vbkx: the files of an unknown record not named: $(head -2 solv1.x.log)"
fi
check '[ $(grep -c "\-I-" solf.log) -ge 1 ] && [ $(find solf.r -type f | wc -l) -ge 5 ]' "a SOLID cut by a lost block: the files before the damage not given back ($(find solf.r -type f | wc -l))"

#	A byte changed past PAYLEN of a good block - no TAG covers it - and a bad block in the same group: rebuilt all the same
rm -rf tailt && cp -r sol/t/a tailt
for E in "/ENCRYPT /KEY_FILE=key" ""; do
	#	A last group of two DATA blocks or more: a file more until there is one
	for N in 1 2 3 4 5 6 7 8 9 10 11 12; do
		rm -f tail.bck; $VB tailt tail.bck /PARITY=2 /GROUP_SIZE=5 /BLOCK_SIZE=16384 $E > /dev/null 2>&1
		python3 - tail.bck <<'PYEOF'
import sys, struct
d = open(sys.argv[1], 'rb').read(); B = struct.unpack_from('<I', d, 8)[0]
t = [d[i * B + 12] for i in range(len(d) // B)]
x = [i for i, v in enumerate(t) if v == 2]
sys.exit(0 if t[x[-1] - 2] in (1, 5) else 1)
PYEOF
		[ $? = 0 ] && break
		head -c 9000 /dev/zero | tr '\0' 'x' > tailt/pad$N
	done
	python3 - tail.bck <<'PYEOF'
import sys, zlib, struct
p = sys.argv[1]; d = bytearray(open(p, 'rb').read()); B = struct.unpack_from('<I', d, 8)[0]; P = B - 64
def reseal(o):
	struct.pack_into('<I', d, o + 60, 0); struct.pack_into('<I', d, o + 60, zlib.crc32(bytes(d[o:o + B])))
blk = [(i, d[i * B + 12], struct.unpack_from('<H', d, i * B + 14)[0], struct.unpack_from('<I', d, i * B + 48)[0]) for i in range(len(d) // B)]
crypt = any(t == 5 for _, t, _, _ in blk); dt = 5 if crypt else 1; room = P - (32 if crypt else 0)
# The last DATA block with room past PAYLEN, and another DATA block of its group
for i, t, g, n in reversed(blk):
	if t == dt and g > 0 and n + 16 < room and blk[i - 1][1] == dt:
		o = i * B; d[o + 64 + n + 8] ^= 0x5A; reseal(o)
		# The other one bad: by its TAG when encrypted, else by its CRC - a plain block whose CRC is sealed again cannot be told
		o = (i - 1) * B; d[o + 64 + 100] ^= 0x5A
		if crypt:
			reseal(o)
		break
else:
	sys.exit(1)
open(p, 'wb').write(d)
PYEOF
	RC0=$?
	rm -rf tail.r; $VB tail.bck tail.r ${E#/ENCRYPT } > tail.log 2>&1
	RC=$?
	check '[ $RC0 = 0 ] && [ $RC -le 1 ] && ! grep -q "BLKLOST\|PARITYERR" tail.log && same_tree tailt tail.r/tailt' "${E:-plain}: a byte past PAYLEN spoilt the repair of its group (rc $RC0/$RC): $(grep -E -- '-[EFW]-' tail.log | head -2)"
done

#	An encrypted saveset whose ETRAILER fails its TAG: restored all the same, without its catalog (before X01-22: nothing, no word)
rm -f etrl.bck; $VB sol/t/a etrl.bck /ENCRYPT /KEY_FILE=key > /dev/null 2>&1
python3 - etrl.bck <<'PYEOF'
import sys, zlib, struct
p = sys.argv[1]; d = bytearray(open(p, 'rb').read()); B = struct.unpack_from('<I', d, 8)[0]; o = len(d) - B
d[o + 64 + 10] ^= 0x5A
struct.pack_into('<I', d, o + 60, 0); struct.pack_into('<I', d, o + 60, zlib.crc32(bytes(d[o:o + B])))
open(p, 'wb').write(d)
PYEOF
rm -rf etrl.r; $VB etrl.bck etrl.r /KEY_FILE=key > etrl.log 2>&1
RC=$?
check '[ $RC = 1 ] && grep -q BLKFORGED etrl.log && same_tree sol/t/a etrl.r/a' "an ETRAILER that fails its TAG: not restored (rc $RC): $(grep -E -- '-[EFW]-' etrl.log | head -2)"
$VB etrl.bck /LIST /KEY_FILE=key > etrl.lst 2>&1
check 'grep -q "a/f17.txt" etrl.lst' "an ETRAILER that fails its TAG: not listed: $(head -2 etrl.lst)"

tap_end
