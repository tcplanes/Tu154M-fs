#!/bin/sh
cd "$(dirname "$0")" || exit 1
[ -f relay.pid ] && kill "$(cat relay.pid)" 2>/dev/null && echo stopped; rm -f relay.pid
