#!/bin/bash
# Invoke through tools/scripts/mm_chroot.sh.
set -eu
cd "$(dirname "$0")/../.."
out=../../out/ponreason
cc -Wall -Wextra -Werror tests/ponreason/policy.c -o "$out/test-policy"
"$out/test-policy"
for policy in 0 1; do
    cc -Wall -Wextra -Werror -Itests/ponreason/include \
        -DLK2ND_KYF31_PON_POLICY=$policy tests/ponreason/integration.c \
        -o "$out/test-integration-$policy"
    "$out/test-integration-$policy"
done
echo 'PASS: policy matrix and integration (policy=0/1)'
