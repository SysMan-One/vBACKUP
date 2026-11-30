#+++
#	FACILITY:	VBACKUP - OpenVMS BACKUP-style saveset utility for Linux
#	MODULE:		test/CMakeLists.txt
#	ABSTRACT:	Tests of the VBACKUP facility: the unit tests of the
#			saveset core and the functional test of the utility.
#	AUTHOR:		StarLet Squad and Ruslan R. Laishev (AKA: BadAss SysMan)
#	CREATION DATE:	 3-OCT-2026
#
#	MODIFICATION HISTORY:
#
#		29-NOV-2026	RRL	X-26 : NOMEM sweeps /EXTRACT, the restore /PHYSICAL, vbkx -
#					VBKXDYN, vbkx linked dynamically, for the shim - and the
#					WCX plugin through test/wcx_harness (TheWorks todo of
#					29-NOV-2026).
#
#		29-NOV-2026	RRL	X-25 : FAULT, the catalog spool failing, a catalog short of an
#					entry before the readers, /CONFIRM without a terminal, a base
#					not resolved, names past 4 KB (TheWorks todos of 29-NOV-2026).
#
#		29-NOV-2026	RRL	X-24 : NOMEM, an out-of-memory at every allocation of a save
#					(TheWorks todo of 29-NOV-2026).
#
#		29-NOV-2026	RRL	X-23 : PRESTRESS, the read-ahead under stress (TheWorks 48-102).
#
#		29-NOV-2026	RRL	X-22 : SCAN, lib/vbkscn.c against the code it replaced.
#
#		27-OCT-2026	CLD	X-21 : The scratch trees under VBACKUP_TESTDIR: TMPDIR at the
#					time of the configuration, else the build tree - a /tmp
#					of tmpfs is too small for them on a small board.
#
#		 6-OCT-2026	RRL	X-20 : memcheck.sh - valgrind, with -DVBACKUP$M_MEMCHECK=ON.
#
#		 6-OCT-2026	RRL	X-18 : winutil.sh gets fakessh.exe.
#
#		 6-OCT-2026	RRL	X-17 : winutil.sh - vbackup.exe under wine.
#
#		 5-OCT-2026	RRL	X-14 : damage.sh and smoke.sh with /PARITY.
#
#		 5-OCT-2026	RRL	X-13 : VMS, the savesets of OpenVMS BACKUP.
#
#		 4-OCT-2026	RRL	X-05 : WCX, the WCX plugin natively; WCXWIN, its Windows
#					builds under wine.
#
#		 4-OCT-2026	RRL	X-05 : PLUGINS, the plugins of MC and far2l.
#
#		 4-OCT-2026	RRL	X-04 : WIN, vbkx.exe under wine.
#
#		 4-OCT-2026	RRL	X-03 : GEEKS, vbkx-go and vbkx-rs, when they are built;
#					vbkx-pl, when there is a perl.
#
#		 3-OCT-2026	RRL	X-02 : DAMAGE, the saveset under random damage; VBKX
#					to SMOKE and DAMAGE.
#
#		 3-OCT-2026	RRL	X-01 : Initial version.
#---

add_executable(units units.c)
target_link_libraries(units PRIVATE vbkcore vbackup_options)

#
#	The scratch trees go under the build tree by default: an ext4/xfs one,
#	where user xattrs and chattr flags exist - a tmpfs /tmp has neither,
#	and on a small board it is too small for smoke and damage.  When the
#	build tree itself is on such a /tmp, give TMPDIR (a real file system)
#	at the time of the configuration, or VBACKUP_TESTDIR outright:
#
#		TMPDIR=/var/tmp cmake -S . -B build
#
if ( DEFINED ENV{TMPDIR} AND NOT "$ENV{TMPDIR}" STREQUAL "" )
	set(L_TESTDIR "$ENV{TMPDIR}/vbackup-test-${VBACKUP$K_IDENT}")
else()
	set(L_TESTDIR "${CMAKE_CURRENT_BINARY_DIR}")
endif()

set(VBACKUP_TESTDIR "${L_TESTDIR}" CACHE PATH "Directory the scratch trees of the tests go under")
message(STATUS "VBACKUP: the scratch trees of the tests under ${VBACKUP_TESTDIR}")

add_test(NAME units COMMAND units ${VBACKUP_TESTDIR}/units.d)

add_test(NAME smoke
	COMMAND ${CMAKE_COMMAND} -E env
		VBACKUP=$<TARGET_FILE:vbackup>
		VBKX=$<TARGET_FILE:vbkx>
		SCRATCH=${VBACKUP_TESTDIR}/smoke.d
		sh ${CMAKE_CURRENT_SOURCE_DIR}/smoke.sh)

#	Fewer rounds than a run by hand (ROUNDS=30 is the default): it is a test of every build
add_test(NAME damage
	COMMAND ${CMAKE_COMMAND} -E env
		VBACKUP=$<TARGET_FILE:vbackup>
		VBKX=$<TARGET_FILE:vbkx>
		SCRATCH=${VBACKUP_TESTDIR}/damage.d
		ROUNDS=15
		sh ${CMAKE_CURRENT_SOURCE_DIR}/damage.sh)

#	The savesets of OpenVMS BACKUP (test/vms): VBACKUP and vbkx against BACKUP's own listing
add_test(NAME vms
	COMMAND ${CMAKE_COMMAND} -E env
		VBACKUP=$<TARGET_FILE:vbackup>
		VBKX=$<TARGET_FILE:vbkx>
		SCRATCH=${VBACKUP_TESTDIR}/vms.d
		sh ${CMAKE_CURRENT_SOURCE_DIR}/vms.sh)

#	The extractors for the geeks, those that the toolchains here could build
if ( VBACKUP_GEEKS )
	set(L_ENV VBACKUP=$<TARGET_FILE:vbackup> VBKX=$<TARGET_FILE:vbkx> SCRATCH=${VBACKUP_TESTDIR}/geeks.d)

	if ( "go" IN_LIST VBACKUP_GEEKS )
		list(APPEND L_ENV VBKXGO=${CMAKE_BINARY_DIR}/vbkx-go)
	endif()

	if ( "rs" IN_LIST VBACKUP_GEEKS )
		list(APPEND L_ENV VBKXRS=${CMAKE_BINARY_DIR}/vbkx-rs)
	endif()

	#	Nothing to build: the script itself, run by perl
	if ( "pl" IN_LIST VBACKUP_GEEKS )
		list(APPEND L_ENV VBKXPL=${CMAKE_SOURCE_DIR}/tools/perl/vbkx.pl)
	endif()

	add_test(NAME geeks COMMAND ${CMAKE_COMMAND} -E env ${L_ENV} sh ${CMAKE_CURRENT_SOURCE_DIR}/geeks.sh)
endif()

#	valgrind memcheck over the utility and test/units: asked for only - slow on a small board
option(VBACKUP$M_MEMCHECK "Run VBACKUP and test/units under valgrind memcheck (test memcheck)" OFF)

if ( VBACKUP$M_MEMCHECK )
	find_program(VBACKUP_VALGRIND valgrind)

	if ( VBACKUP_VALGRIND )
		add_test(NAME memcheck COMMAND ${CMAKE_COMMAND} -E env VBACKUP=$<TARGET_FILE:vbackup> UNITS=$<TARGET_FILE:units>
			VALGRIND=${VBACKUP_VALGRIND} SCRATCH=${VBACKUP_TESTDIR}/memcheck.d sh ${CMAKE_CURRENT_SOURCE_DIR}/memcheck.sh)
		set_tests_properties(memcheck PROPERTIES TIMEOUT 7200)
	else()
		message(STATUS "VBACKUP: VBACKUP$M_MEMCHECK - no valgrind")
	endif()
endif()

#	vbkx.exe under wine: only when both are there (a few seconds)
if ( VBACKUP_WINVBKX AND VBACKUP_WINE )
	add_test(NAME win COMMAND ${CMAKE_COMMAND} -E env VBACKUP=$<TARGET_FILE:vbackup> VBKX=$<TARGET_FILE:vbkx>
		VBKXEXE=${VBACKUP_WINVBKX} WINE=${VBACKUP_WINE} SCRATCH=${VBACKUP_TESTDIR}/win.d
		sh ${CMAKE_CURRENT_SOURCE_DIR}/win.sh)
endif()

#	vbackup.exe under wine, both ways (half a minute); its objects for the look at its imports
if ( VBACKUP_WINEXE AND VBACKUP_WINE )
	find_program(VBACKUP_MINGWNM x86_64-w64-mingw32-nm)

	add_test(NAME winutil COMMAND ${CMAKE_COMMAND} -E env VBACKUP=$<TARGET_FILE:vbackup> VBACKUPEXE=${VBACKUP_WINEXE}
		WINE=${VBACKUP_WINE} OBJDIR=${CMAKE_BINARY_DIR}/winexe/CMakeFiles/vbackup.dir NM=${VBACKUP_MINGWNM}
		UNITSEXE=${CMAKE_BINARY_DIR}/winexe/units.exe FAKESSHEXE=${CMAKE_BINARY_DIR}/winexe/fakessh.exe
		SCRATCH=${VBACKUP_TESTDIR}/winutil.d sh ${CMAKE_CURRENT_SOURCE_DIR}/winutil.sh)
endif()

#
#	The WCX plugin through test/wcx_harness.c: the Linux .so always; the
#	Windows ones under wine, with a harness built by the same MinGW
#
add_executable(wcx_harness wcx_harness.c)
target_link_libraries(wcx_harness PRIVATE ${CMAKE_DL_LIBS} vbackup_options)
add_dependencies(wcx_harness vbkwcx)

add_test(NAME wcx COMMAND ${CMAKE_COMMAND} -E env VBACKUP=$<TARGET_FILE:vbackup> VBKX=$<TARGET_FILE:vbkx>
	SCRATCH=${VBACKUP_TESTDIR}/wcx.d
	sh ${CMAKE_CURRENT_SOURCE_DIR}/wcx.sh $<TARGET_FILE:wcx_harness> $<TARGET_FILE:vbkwcx>)

if ( VBACKUP_WINE AND (VBACKUP_WCX64 OR VBACKUP_WCX32) )
	set(L_PAIRS "")

	if ( VBACKUP_WCX64 )
		add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/wcx_harness64.exe
			COMMAND ${VBACKUP_MINGW} -O2 -Wall -Wextra -o ${CMAKE_CURRENT_BINARY_DIR}/wcx_harness64.exe
				${CMAKE_CURRENT_SOURCE_DIR}/wcx_harness.c -static -lshell32
			DEPENDS wcx_harness.c
			COMMENT "Building wcx_harness64.exe (MinGW-w64)")
		add_custom_target(wcx-harness64 ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/wcx_harness64.exe)
		list(APPEND L_PAIRS ${CMAKE_CURRENT_BINARY_DIR}/wcx_harness64.exe ${VBACKUP_WCX64})
	endif()

	if ( VBACKUP_WCX32 )
		add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/wcx_harness32.exe
			COMMAND ${VBACKUP_MINGW32} -O2 -Wall -Wextra -o ${CMAKE_CURRENT_BINARY_DIR}/wcx_harness32.exe
				${CMAKE_CURRENT_SOURCE_DIR}/wcx_harness.c -static -lshell32
			DEPENDS wcx_harness.c
			COMMENT "Building wcx_harness32.exe (MinGW-w64, 32 bits)")
		add_custom_target(wcx-harness32 ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/wcx_harness32.exe)
		list(APPEND L_PAIRS ${CMAKE_CURRENT_BINARY_DIR}/wcx_harness32.exe ${VBACKUP_WCX32})
	endif()

	add_test(NAME wcxwin COMMAND ${CMAKE_COMMAND} -E env VBACKUP=$<TARGET_FILE:vbackup> VBKX=$<TARGET_FILE:vbkx>
		WINE=${VBACKUP_WINE} SCRATCH=${VBACKUP_TESTDIR}/wcxwin.d
		sh ${CMAKE_CURRENT_SOURCE_DIR}/wcx.sh ${L_PAIRS})
endif()
#	The plugins of the file managers: the commands always; the real mc and far2l when tmux and they are there
add_test(NAME plugins
	COMMAND ${CMAKE_COMMAND} -E env
		VBACKUP=$<TARGET_FILE:vbackup>
		VBKX=$<TARGET_FILE:vbkx>
		SCRATCH=${VBACKUP_TESTDIR}/plugins.d
		sh ${CMAKE_CURRENT_SOURCE_DIR}/plugins.sh)

#	SCAN: the texts of lib/vbkscn.c ($SCAN_FAO) against the old strtoul/strtol/sscanf code, the corpora
#	of test/scan.c and the /proc/self/mountinfo and /proc/swaps of this machine
add_executable(scan scan.c)
target_link_libraries(scan PRIVATE vbkcore vbackup_options)
add_test(NAME scan COMMAND scan)

#	PRESTRESS: src/vbkpre.c, files passed while the workers read them and their directory given
#	back at once; a block of it written after its free fails the test (TheWorks 48-102)
add_executable(prestress prestress.c)
target_include_directories(prestress PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(prestress PRIVATE vbkcore vbackup_options)
add_test(NAME prestress COMMAND prestress ${VBACKUP_TESTDIR}/prestress.d)

#	NOMEM: the N-th allocation of a save made to fail (test/nomem.c, by LD_PRELOAD), for every N - the
#	save must fail and leave no saveset that passes for complete (TheWorks todo of 29-NOV-2026).
#	Under AddressSanitizer the shim stands in front of its allocator: the paths of failure checked by it too.
#	vbkx is linked statically, out of the reach of LD_PRELOAD: VBKXDYN is the same source linked
#	dynamically, for the test only (not installed); the WCX plugin is swept through wcx_harness.
add_library(nomem MODULE nomem.c)
target_link_libraries(nomem PRIVATE vbackup_options)
add_executable(vbkxdyn ${CMAKE_SOURCE_DIR}/tools/vbkx.c)
target_link_libraries(vbkxdyn PRIVATE vbkcore StarLet::starlet vbackup_options)
add_test(NAME nomem
	COMMAND ${CMAKE_COMMAND} -E env
		VBACKUP=$<TARGET_FILE:vbackup>
		NOMEM=$<TARGET_FILE:nomem>
		VBKX=$<TARGET_FILE:vbkxdyn>
		WCXH=$<TARGET_FILE:wcx_harness>
		WCX=$<TARGET_FILE:vbkwcx>
		SCRATCH=${VBACKUP_TESTDIR}/nomem.d
		sh ${CMAKE_CURRENT_SOURCE_DIR}/nomem.sh)

#	FAULT: the catalog spool of a save failing its writes or its reads (test/fault.c, by LD_PRELOAD), a
#	catalog short of an entry under its TRAILER (test/catcut.c) before every reader, /CONFIRM without a
#	terminal, a base not resolved, names larger than 4 KB (TheWorks todos of 29-NOV-2026)
add_library(fault MODULE fault.c)
target_link_libraries(fault PRIVATE vbackup_options ${CMAKE_DL_LIBS})
add_executable(catcut catcut.c)
target_link_libraries(catcut PRIVATE vbkcore vbackup_options)
add_test(NAME fault
	COMMAND ${CMAKE_COMMAND} -E env
		VBACKUP=$<TARGET_FILE:vbackup>
		VBKX=$<TARGET_FILE:vbkx>
		FAULT=$<TARGET_FILE:fault>
		CATCUT=$<TARGET_FILE:catcut>
		SCRATCH=${VBACKUP_TESTDIR}/fault.d
		sh ${CMAKE_CURRENT_SOURCE_DIR}/fault.sh)
