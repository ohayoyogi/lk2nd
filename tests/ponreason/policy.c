/* SPDX-License-Identifier: BSD-3-Clause */
#include <stdbool.h>
#include <assert.h>
#include "../../app/aboot/kyf31_pon_policy.h"

int main(void)
{
	unsigned pon;
	for (pon = 0; pon < 256; pon++) {
		bool charger_only = (pon & 0x58) && !(pon & 0x87);
		assert(kyf31_pon_allow(pon, 0, 0) == !charger_only);
		/* Software reboots always boot. */
		assert(kyf31_pon_allow(pon, 2, 0));
		assert(kyf31_pon_allow(pon, 0, 0x77665500));
		assert(kyf31_pon_allow(pon, 0, 0x77665502));
	}
	/* Values measured on the device. */
	assert(kyf31_pon_allow(0x80, 0, 0));	/* power key */
	assert(kyf31_pon_allow(0x01, 0, 0));	/* Linux reboot */
	assert(kyf31_pon_allow(0x41, 0, 0));	/* Linux reboot with USB */
	assert(!kyf31_pon_allow(0x40, 0, 0));	/* USB plugged while off */
	assert(!kyf31_pon_allow(0x10, 0, 0));	/* USB_CHG */
	assert(kyf31_pon_allow(0xc0, 0, 0));	/* power key with USB */
	assert(!kyf31_pon_allow(0x40, 0, 0x7766550f));	/* unknown tag */
	return 0;
}
