#!/bin/bash
# User-run only, after installing the new lk2nd and RAM-booting mainline once.
# Writes ordinary files on mounted cache/data only. Never flashes partitions.
set -eu
src=$(cd "$(dirname "$0")/../.." && pwd)
workspace=$(cd "$src/../../../.." && pwd)
out=$workspace/mainline/standalone/out/lk2nd-ext4
mlsh=$workspace/tools/scripts/kyf31_mlsh.py
ping -c 1 -W 2 172.16.42.1 >/dev/null
# Confirm mainline and mounted userdata; do not create anything on an unmounted /data.
"$mlsh" 'set -e; grep -q " /data ext4 " /proc/mounts; test -d /data/local; ! grep -q "^/dev/mmcblk0p17 " /proc/mounts'
"$mlsh" --push "$out/extlinux-payload.tar.gz" /data/local/lk2nd-ext4-payload.tar.gz
"$mlsh" 'set -e; mkdir -p /cache; mount -t ext4 /dev/mmcblk0p17 /cache; trap "umount /cache" EXIT; test ! -e /cache/extlinux; cd /cache; tar -xzf /data/local/lk2nd-ext4-payload.tar.gz; sha256sum -c SHA256SUMS; sync; cd /; umount /cache; trap - EXIT'
"$mlsh" -t 5 'sync; (sleep 2; reboot -f) &'
sleep 8
for ((i=0;i<86;i++)); do
 if ping -c 1 -W 1 172.16.42.1 >/dev/null 2>&1; then
  "$mlsh" 'uname -a; cat /proc/cmdline'
  echo 'USB mainline returned; confirm boot log/UI and that no fastboot boot was issued.'
  exit 0
 fi
 sleep 1
done
echo 'No USB ping within 3 minutes. Stop here; inspect fastboot manually or power-cycle.' >&2
exit 1
