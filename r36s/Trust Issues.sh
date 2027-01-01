#!/bin/bash
# Trust Issues, for ArkOS and other 64-bit handheld systems
cd "$(dirname "$0")/trustissues" || exit 1
chmod +x trustissues 2>/dev/null
# the buttons must be readable by the game
for e in /dev/input/event*; do [ -r "$e" ] || sudo chmod a+r "$e" 2>/dev/null; done
printf '\033c' > /dev/tty1 2>/dev/null
./trustissues > log.txt 2>&1
code=$?
[ $code -ne 0 ] && echo "stopped with code $code" >> log.txt
printf '\033c' > /dev/tty1 2>/dev/null
exit 0
