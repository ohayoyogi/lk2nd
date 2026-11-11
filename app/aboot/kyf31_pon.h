/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef KYF31_PON_H
#define KYF31_PON_H

#include <pm8x41.h>
#include "kyf31_pon_policy.h"

static struct {
	bool active, valid;
	uint8_t pon, warm1, warm2;
} kyf31_pon;

static uint8_t kyf31_pon_read(unsigned addr)
{
	uint8_t value = 0;
	unsigned status = spmi_reg_read(0, addr, &value, 0);

	if (status)
		kyf31_pon.valid = false;
	dprintf(INFO, "KYF31 PON: reg[0x%03x]=0x%02x status=%u\n",
		addr, value, status);
	return value;
}

static void kyf31_pon_snapshot(void)
{
	static const unsigned s1_ms[] = {
		0, 32, 56, 80, 138, 184, 272, 408,
		608, 904, 1352, 2048, 3072, 4480, 6720, 10256
	};
	uint8_t s1, s2, ctl, ctl2;
	unsigned addr;

	if (!lk2nd_device_get_compatible() ||
	    strcmp(lk2nd_device_get_compatible(), "kyocera,kyf31"))
		return;
	kyf31_pon.active = kyf31_pon.valid = true;
	dprintf(INFO, "KYF31 PON: policy=%u (read-only snapshot)\n",
		LK2ND_KYF31_PON_POLICY);
	/* Keep the error status: pm8x41_reg_read() silently returns zero on error.
	 * Registers match pm8x41_get_pon_reason()/get_is_cold_boot(). */
	kyf31_pon.pon = kyf31_pon_read(0x808);
	kyf31_pon_read(0x809);
	kyf31_pon.warm1 = kyf31_pon_read(0x80a);
	kyf31_pon.warm2 = kyf31_pon_read(0x80b);
	for (addr = 0x80c; addr <= 0x80f; addr++)
		kyf31_pon_read(addr);
	kyf31_pon_read(0x810);
	kyf31_pon_read(0x88f);
	dprintf(INFO, "KYF31 PON: KPDPWR=%u HARD_RST=%u SMPL=%u charger_hint=%u warm_pshold=%u\n",
		!!(kyf31_pon.pon & 0x80), !!(kyf31_pon.pon & 1),
		!!(kyf31_pon.pon & 2), !!(kyf31_pon.pon & 0x58),
		!!(kyf31_pon.warm1 & 2));
	s1 = kyf31_pon_read(0x840);
	s2 = kyf31_pon_read(0x841);
	ctl = kyf31_pon_read(0x842);
	ctl2 = kyf31_pon_read(0x843);
	dprintf(INFO, "KYF31 PON: KPDPWR S1=%u ms S2=%u ms type=%u enabled=%u\n",
		s1_ms[s1 & 15], (s2 & 7) ? (1U << (s2 & 7)) * 10 : 0,
		ctl & 15, !!(ctl2 & 0x80));
	/* Combined POWER+RESIN can reset even when POWER alone is disabled. */
	for (addr = 0x844; addr <= 0x84b; addr++)
		kyf31_pon_read(addr);
}

/* Return true to keep fastboot available if a read failed. */
static bool kyf31_pon_apply(unsigned reason, bool fastboot, bool recovery)
{
	bool allow;

	if (!kyf31_pon.active)
		return false;
	allow = kyf31_pon_allow(kyf31_pon.pon, kyf31_pon.warm1, reason);
	dprintf(INFO, "KYF31 PON: reboot=0x%08x valid=%u allow=%u escape=%u recovery=%u policy=%u\n",
		reason, kyf31_pon.valid, allow, fastboot, recovery,
		LK2ND_KYF31_PON_POLICY);
#if LK2ND_KYF31_PON_POLICY
	if (!kyf31_pon.valid) {
		dprintf(INFO, "KYF31 PON: read failed; stay in fastboot\n");
		return true;
	}
	if (!allow && !fastboot && !recovery) {
		uint8_t trig = kyf31_pon_read(0x880);

		/*
		 * Powering off with the cable still present starts the phone
		 * again through CBLPWR. Drop the charger triggers first; the
		 * PMIC keeps them cleared until the battery is removed, and the
		 * power key (and RTC/SMPL) still start the phone.
		 */
		if (kyf31_pon.valid) {
			trig &= ~KYF31_PON_CHARGER;
			spmi_reg_write(0, 0x880, &trig, 0);
			trig = kyf31_pon_read(0x880);
		}
		dprintf(INFO, "KYF31 PON: charger-only start; shutdown (trigger=0x%02x)\n",
			trig);
		shutdown_device();
		return true;
	}
#endif
	return false;
}
#endif
