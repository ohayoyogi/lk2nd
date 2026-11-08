#!/bin/bash
# All compilation and filesystem-image preparation go through the build wrapper.
set -eu
src=$(cd "$(dirname "$0")/../.." && pwd)
workspace=$(cd "$src/../../../.." && pwd)
out=$workspace/mainline/standalone/out/lk2nd-ext4
mkdir -p "$out"
"$workspace/tools/scripts/mm_chroot.sh" "cd '$src' && tests/ext4/build-host.sh '$out' && python3 tests/ext4/run.py '$out'" > "$out/tests.log" 2>&1
tail -n 1 "$out/tests.log"
