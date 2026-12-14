#!/bin/bash
# first contact on the Mac: build, capture the transcript, print diag, launch
# send build.log back if it fails
set -u
set -o pipefail
cd "$(dirname "$0")/.." || exit 1
LOG="$PWD/build.log"
echo "== $(date) ==" | tee "$LOG"
echo "sw_vers: $(sw_vers -productVersion)  arch: $(uname -m)" | tee -a "$LOG"

xcode-select -p >/dev/null 2>&1 || { echo "no command line tools - run: xcode-select --install"; exit 1; }

if make 2>&1 | tee -a "$LOG"; then
  echo "-- build ok --" | tee -a "$LOG"
else
  echo "-- build FAILED, send $LOG --" | tee -a "$LOG"
  exit 1
fi

BIN="$PWD/dist/gogobypass.app/Contents/MacOS/gogobypass"
"$BIN" --diag | tee -a "$LOG"

echo
echo "diag written to $LOG"
open dist/gogobypass.app
echo "grant Accessibility for gogobypass, then relaunch it."
