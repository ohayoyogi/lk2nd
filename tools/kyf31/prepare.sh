#!/bin/bash
# Snapshot the already-built kernel/initramfs. No phone access or shared builds.
set -eu
src=$(cd "$(dirname "$0")/../.." && pwd)
workspace=$(cd "$src/../../../.." && pwd)
out=$workspace/mainline/standalone/out/lk2nd-ext4
stage=$out/payload/extlinux
mkdir -p "$stage"
cat "$workspace/mainline/build/arch/arm/boot/zImage" \
 "$workspace/mainline/build/arch/arm/boot/dts/qcom/qcom-msm8909-kyocera-kyf31.dtb" > "$stage/zImage-dtb"
cp "$workspace/mainline/build/arch/arm/boot/dts/qcom/qcom-msm8909-kyocera-kyf31.dtb" "$stage/kyf31.dtb"
cp "$workspace/mainline/initramfs-kyf31.cpio.gz" "$stage/initramfs.cpio.gz"
cat > "$stage/extlinux.conf" <<'CONF'
default mainline
label mainline
 linux zImage-dtb
 initrd initramfs.cpio.gz
 fdt kyf31.dtb
 append console=tty0 lk2nd.pass-simplefb clk_ignore_unused pd_ignore_unused loglevel=7 ignore_loglevel lk2nd.pass-ramoops=zap panic=5
CONF
(cd "$out/payload" && sha256sum extlinux/* > SHA256SUMS && tar -czf "$out/extlinux-payload.tar.gz" extlinux SHA256SUMS)
