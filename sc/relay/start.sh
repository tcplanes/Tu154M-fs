#!/bin/sh
# start the T154 relay (no-op when it already runs). Logs: relay.log (rotated at 5 MB)
cd "$(dirname "$0")" || exit 1
if [ -f relay.pid ] && kill -0 "$(cat relay.pid)" 2>/dev/null; then echo "running (pid $(cat relay.pid))"; exit 0; fi
[ -f relay.log ] && [ "$(stat -c %s relay.log)" -gt 5000000 ] && mv -f relay.log relay.log.1
nohup node relay.js >> relay.log 2>&1 &
echo $! > relay.pid
sleep 1
if kill -0 "$(cat relay.pid)" 2>/dev/null; then echo "started (pid $(cat relay.pid))"; else echo "FAILED - see relay.log"; tail -5 relay.log; exit 1; fi
