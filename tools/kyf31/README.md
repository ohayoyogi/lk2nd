# KYF31 ext4 boot preparation

These tools do not flash the phone. `build.sh`, `prepare.sh`, and
`../../tests/ext4/run.sh` work on host files only. Builds use the workspace's
`tools/scripts/mm_chroot.sh` wrapper. Outputs go to
`mainline/standalone/out/lk2nd-ext4`.

- `build.sh`: build lk2nd with a 5-second POWER-key escape window, sign AVB1,
  verify the signature, and record SHA-256 hashes.
- `prepare.sh`: snapshot the existing mainline kernel, DTB, and initramfs into
  an `extlinux-payload.tar.gz` archive. Relative paths work on both cache
  `/extlinux` and userdata `/boot/extlinux`.
- `verify-signature.py IMAGE`: verify AVB1 authenticated attributes and RSA
  SHA-256 signature, including QCDT.
- `test-device.sh`: **user-run device operation**, only after installing the
  new lk2nd through KEDL and RAM-booting mainline once. Install the payload on
  mounted cache, verify file hashes, unmount cache, and reboot. Refuse to
  overwrite an existing `/cache/extlinux`. Stop if USB ping does not return
  within three minutes. This script has not been run by the implementation
  agent.

The Japanese deployment/rollback report is at
`mainline/standalone/out/lk2nd-ext4/report.md`. Journal replay is deliberately
unsupported: a filesystem with `needs_recovery` is rejected. In particular,
`sync; reboot -f` is insufficient for a mounted userdata boot filesystem;
use clean unmount/remount read-only, or prefer cache.
