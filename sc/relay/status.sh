#!/bin/sh
cd "$(dirname "$0")" || exit 1
if [ -f relay.pid ] && kill -0 "$(cat relay.pid)" 2>/dev/null; then echo "running (pid $(cat relay.pid))"; else echo "NOT running"; fi
tail -5 relay.log 2>/dev/null
