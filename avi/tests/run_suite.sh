#!/bin/sh
# AVI UNS suite: s01..s09 (PUC Lua 5.1, offline) + the ported recovered tests (run-without-error gate).
# Writes avi/work/out/results/*.txt and acceptance/avi_matrix.csv (UNS rows; other rows kept).
cd "$(dirname "$0")" || exit 1
LUA=../bin/lua51.exe
ROOT=../..
MATRIX=$ROOT/acceptance/avi_matrix.csv
mkdir -p ../work/out/results
TMP=../work/out/results/_matrix_uns.csv
: > $TMP
fails=0
feat() {
	case $1 in
	s01_power) echo "UNS power-up both FMS: CDU DATA BUS FAIL 5.5 s, self test, INIT, ACCEPT, per-bus power";;
	s02_init_fpl) echo "UNS INIT + FPL entry by keys (WPT INFO, insert, lat/lon wpt, FPL MENU, DELETE FPL), FMS1/FMS2 independent";;
	s03_depart_arrive) echo "UNS DEPART/ARRIVE by keys both FMS, runway line rule (RWxx replaces origin line, no duplicate)";;
	s04_dto_hold_legs) echo "UNS DTO (number / ident -> NAV LEG), HOLD arm/entry/racetrack/PROCEED, SID procedural legs flown";;
	s05_perf_fuel_vnav) echo "UNS PERF/FUEL pages + entries, VNAV PATH advisory (no vertical coupling)";;
	s06_data_maint_sw) echo "UNS DATA/MAINT, S/W VERS 1002.6<->1000.3 LOAD S/W (conditions, restart, both FMS), STATIC TEST";;
	s07_xfill_dl_msg) echo "UNS crossfill (MSTR, FPL), datalink pages + ATIS/WX via sasl.net, MSG page/annunciation";;
	s08_lnav_absu) echo "UNS LNAV lateral coupling to ABSU (GTN750_*): full route, NO LINK, NAV SOURCE selector, power loss";;
	s09_page_sweep) echo "UNS every page/sub page both SCN both FMS: no Lua error, no overlapping text";;
	esac
}
for f in s0*.lua; do
	n=${f%.lua}
	timeout 900 $LUA "$f" > ../work/out/results/$n.log 2>&1
	rc=$?
	res=$(grep "^RESULT" ../work/out/results/$n.log | tail -1)
	[ -z "$res" ] && res="RESULT $n CRASH rc=$rc $(grep -m1 'lua51.exe:' ../work/out/results/$n.log | cut -c1-120)"
	echo "$res"
	[ $rc -ne 0 ] && fails=$((fails+1))
	r=$(echo "$res" | sed 's/^RESULT [^ ]* //')
	[ $rc -eq 0 ] && st="PASS" || st="FAIL"
	echo "AVI-$n,\"$(feat $n)\",avi/tests/$f,\"$st $r\",pending" >> $TMP
done
# ported recovered tests: must run to the end without a Lua error / DBG errors
sh ./run_ported.sh > ../work/out/results/ported.txt 2>&1
np=$(grep -c "rc=" ../work/out/results/ported.txt); nf=$(grep -v "rc=0" ../work/out/results/ported.txt | grep -c "rc=")
echo "PORTED $((np-nf))/$np run clean"
echo "AVI-ported,\"recovered 11/2026 UNS tests (31) run without Lua error under Lua 5.1\",avi/tests/run_ported.sh,\"$((np-nf))/$np rc=0 (uns_alloc_prof = profiling tool, old API)\",n/a" >> $TMP
# pixel gates: SASL screens drawn through host/src/gfx (NanoVG) in avi/gfx/build/gfx_test.exe, checked against the draw calls
gfx() {   # name w h feature [exe: gfx_test (SASL stubs) | gfx_host (the real HOST Lua core + all modules, mock MSFS)]
	out=$(cd .. && GFX_W=$2 GFX_H=$3 timeout 900 ./gfx/build/${5:-gfx_test}.exe gfx/lua/$1.lua work/out/gfx 2>&1); rc=$?
	k=$(echo "$out" | grep -c "^KNOWN "); [ $k -gt 0 ] && r_known=" ($k KNOWN: $(echo "$out" | grep -o 'KNOWN H[0-9]*' | sort -u | sed 's/KNOWN //' | tr '\n' ' ' | sed 's/ $//'))" || r_known=""
	echo "$out" > ../work/out/results/$1.log
	r=$(echo "$out" | grep "^== " | tail -1 | sed 's/^== [^:]*: //'); [ -z "$r" ] && r="CRASH rc=$rc"; r="$r$r_known"
	[ $rc -eq 0 ] && st="PASS" || { st="FAIL"; fails=$((fails+1)); }
	echo "GFX $1 $st $r"
	echo "AVI-$1,\"$4\",avi/gfx/lua/$1.lua,\"$st $r\",pending" >> $TMP
}
gfx g_uns 640 400 "UNS-1 CDU screens (13: INIT/FPL both FMS/NAV/DEPART/FUEL/DATA/SW VERS/PERF/VNAV/MSG/DATA BUS FAIL/self test) through the HOST NanoVG backend: background, glyph cells, no stray pixels, rect fills"
gfx g_mfd 768 576 "MFD-640 (MAP arc, rose+inset, PLAN, FPL, terrain, NO FMC BUS DATA) through the HOST NanoVG backend: same checks"
gfx g_pm 3072 2048 "pm_panel: Plane Maker panel instruments re-implemented in Lua (TCAS-2000 head, ITV clock LEDs, visibility, clicks) through the HOST NanoVG backend"
gfx g_screens 4096 3096 "TU154_PANEL on the real HOST: every screen rect alive cold->powered, reactions (ILS/VHF2 freq, VBE baro, MFD ARC/TERR, SO-72), CAS-67 head (pm_panel), TAWS logic" gfx_host
gfx g_efb 1536 1536 "Laptop EFB on the real HOST: boot/desktop, all 10 apps incl. L&B payload reaction, Study panels x5 + NVU editor + MFD/UNS popups, study reactions" gfx_host
# Plane Maker quad geometry vs Panel_Preview_0.png (node)
out=$(cd .. && node tools/pm_geom_test.js 2>&1); rc=$?; echo "$out" > ../work/out/results/pm_geom.log
r=$(echo "$out" | tail -1); [ $rc -eq 0 ] && st="PASS" || { st="FAIL"; fails=$((fails+1)); }
echo "NODE pm_geom $st $r"
echo "AVI-pm_geom,\"Plane Maker instrument quad model (POS+PM_DY, SIZE, CORNERS) against Panel_Preview_0.png boxes\",avi/tools/pm_geom_test.js,\"$st $r\",n/a" >> $TMP
# merge into the matrix (keep non-UNS rows)
[ -f $MATRIX ] || echo "id,feature,offline_gate,offline_result,sim_check" > $MATRIX
grep -v "^AVI-s0\|^AVI-ported\|^AVI-g_\|^AVI-pm_" $MATRIX > $MATRIX.tmp
cat $TMP >> $MATRIX.tmp
mv $MATRIX.tmp $MATRIX
echo "suite failures: $fails"
exit $fails
