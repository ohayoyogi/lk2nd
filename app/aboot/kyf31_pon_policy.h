/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef KYF31_PON_POLICY_H
#define KYF31_PON_POLICY_H

/*
 * PM8916 PON_REASON1 (0x808) bits as measured on a KYF31:
 *   power key 0x80, Linux/PS_HOLD reboot 0x01 (0x41 with USB),
 *   USB plugged while off, or battery inserted with USB 0x40 (CBLPWR).
 * A battery inserted without USB does not power the phone on.
 */
#define KYF31_PON_KPDPWR	0x80
#define KYF31_PON_CHARGER	0x58	/* CBLPWR | USB_CHG | DC_CHG */
#define KYF31_PON_INTENT	0x87	/* KPDPWR | RTC | SMPL | HARD_RESET */

/* Refuse only a start caused by the charger alone; boot on anything else. */
static bool kyf31_pon_allow(unsigned pon, unsigned warm1, unsigned reason)
{
	if ((reason & 0xfffffff0U) == 0x77665500U &&
	    (reason & 15) <= 10)
		return true;
	/* PS_HOLD warm reset is software initiated. */
	if (warm1 & 2)
		return true;
	if (pon & KYF31_PON_INTENT)
		return true;
	return !(pon & KYF31_PON_CHARGER);
}
#endif
