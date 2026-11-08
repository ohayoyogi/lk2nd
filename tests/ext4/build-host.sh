#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
out=${1:?output directory required}
mkdir -p "$out"
cc -g -O1 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare \
  -fsanitize=undefined -fno-sanitize-recover=all \
  -include tests/ext4/include/compat.h -Itests/ext4/include -Ilib/fs/ext2 \
  tests/ext4/host.c lib/fs/ext2/{ext2,io,file,dir}.c lib/bcache/bcache.c -o "$out/host"
