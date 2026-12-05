#!/bin/sh
# cron: @reboot and every 5 minutes - restarts the relay if it is not running
cd "$(dirname "$0")" || exit 1
if ! { [ -f relay.pid ] && kill -0 "$(cat relay.pid)" 2>/dev/null; }; then ./start.sh >/dev/null 2>&1; fi
