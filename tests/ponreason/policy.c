/* SPDX-License-Identifier: BSD-3-Clause */
#include <stdbool.h>
#include <assert.h>
#include "../../app/aboot/kyf31_pon_policy.h"

int main(void)
{
	unsigned pon;
	for (pon = 0; pon < 256; pon++) {
		assert(kyf31_pon_allow(pon, 0, 0) ==
		       (!!(pon & 0x80) && !(pon & 3)));
		assert(kyf31_pon_allow(pon, 2, 0) == !(pon & 3));
		assert(kyf31_pon_allow(pon, 0, 0x77665500));
		assert(kyf31_pon_allow(pon, 0, 0x77665501));
		assert(kyf31_pon_allow(pon, 0, 0x77665502));
	}
	assert(!kyf31_pon_allow(0, 0x80, 0)); /* POWER warm reset */
	assert(!kyf31_pon_allow(1, 1, 0)); /* hard reset, other warm source */
	assert(!kyf31_pon_allow(0x18, 0, 0)); /* charger */
	assert(!kyf31_pon_allow(0, 0, 0x12345678));
	assert(!kyf31_pon_allow(0, 0, 0x7766550f));
	return 0;
}
