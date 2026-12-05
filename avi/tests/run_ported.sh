#!/bin/sh
# run every ported (recovered) UNS test under PUC Lua 5.1, one line per test: exit code, runtime error, DBG errors
cd "$(dirname "$0")/ported" || exit 1
LUA=../../bin/lua51.exe
mkdir -p ../../work/out/ported_logs
for f in *.lua; do
	[ "$f" = wind_push.lua ] && continue
	t0=$(date +%s)
	timeout 600 $LUA "$f" > "../../work/out/ported_logs/${f%.lua}.txt" 2>&1
	rc=$?
	t1=$(date +%s)
	err=$(grep -m1 "lua51.exe:" "../../work/out/ported_logs/${f%.lua}.txt" | cut -c1-160)
	echo "$f rc=$rc $((t1-t0))s $err"
done
