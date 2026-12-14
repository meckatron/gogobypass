#!/bin/bash
# starts gogobypass, building it first if dist/ is missing
set -u
cd "$(dirname "$0")/.." || exit 1

if [ ! -x dist/gogobypass.app/Contents/MacOS/gogobypass ]; then
  echo "building…"
  make || exit 1
fi

open dist/gogobypass.app
