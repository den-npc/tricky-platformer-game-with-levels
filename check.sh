#!/bin/sh
# Solve all levels in parallel (FROM=51 TO=60 for a few). Usage: ./check.sh [frames per input, default 10]
cd "$(dirname "$0")"; O=${OUT_DIR:-$(mktemp -d)}
seq ${FROM:-1} ${TO:-100} | OUT_DIR=$O xargs -P "$(nproc)" -I{} sh -c 'OUT=$OUT_DIR/s{}.json node solve.js '"${1:-10}"' {}' | sort -V
