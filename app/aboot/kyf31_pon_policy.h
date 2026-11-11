/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef KYF31_PON_POLICY_H
#define KYF31_PON_POLICY_H

/* Software restart tags survive hard reboot on some boot chains. */
static bool kyf31_pon_allow(unsigned pon, unsigned warm1, unsigned reason)
{
	if ((reason & 0xfffffff0U) == 0x77665500U &&
	    (reason & 15) <= 10)
		return true;
	/* HARD_RST/SMPL override stale key and warm-reset latches. */
	if (pon & 3)
		return false;
	/* PS_HOLD warm reset is software initiated; the first aboot may already
	 * have consumed its restart tag. Other warm sources do not qualify. */
	if (warm1 & 2)
		return true;
	return !!(pon & 0x80);
}
#endif
