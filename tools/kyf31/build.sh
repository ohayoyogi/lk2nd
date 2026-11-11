#!/bin/bash
# Build only in the designated chroot, sign locally, never access the phone.
set -eu
src=$(cd "$(dirname "$0")/../.." && pwd)
workspace=$(cd "$src/../../../.." && pwd)
out=$workspace/mainline/standalone/out/lk2nd-ext4
mkdir -p "$out"
# QCDT input-list changes are not tracked by upstream make dependencies.
rm -f "$out/build-lk2nd-msm8909/qcdt.img"
"$workspace/tools/scripts/mm_chroot.sh" "cd '$src' && make -j4 TOOLCHAIN_PREFIX=arm-none-eabi- BOOTLOADER_OUT='$out' LK2ND_BOOT_ESCAPE_MS=5000 LK2ND_KYF31_PON_POLICY=${LK2ND_KYF31_PON_POLICY:-1} LK2ND_FORCE_FASTBOOT=${LK2ND_FORCE_FASTBOOT:-0} lk2nd-msm8909" > "$out/build.log" 2>&1
cp "$out/build-lk2nd-msm8909/lk2nd.img" "$out/lk2nd-kyf31-ext4.img"
python3 "$workspace/tools/scripts/avb1_sign.py" "$out/lk2nd-kyf31-ext4.img" /boot \
 "$src/lk2nd/certs/verity.pk8" "$src/lk2nd/certs/verity.x509.pem" "$out/lk2nd-kyf31-ext4-signed.img"
python3 "$src/tools/kyf31/verify-signature.py" "$out/lk2nd-kyf31-ext4-signed.img"
sha256sum "$out"/lk2nd-kyf31-ext4*.img > "$out/images.sha256"
