/* SPDX-License-Identifier: BSD-3-Clause */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#define INFO 1
static void test_log(int level, const char *fmt, ...)
{
	(void)level;
	(void)fmt;
}
#define dprintf test_log
static const char *compatible = "kyocera,kyf31";
static const char *lk2nd_device_get_compatible(void) { return compatible; }
static unsigned shutdowns;
void shutdown_device(void) { shutdowns++; }
static uint8_t registers[0x900];
static unsigned fail_addr;
#include "../../app/aboot/kyf31_pon.h"
uint32_t spmi_reg_read(uint32_t slave, uint16_t addr, uint8_t *value, uint8_t priority)
{
	assert(slave == 0 && priority == 0 && addr < sizeof(registers));
	*value = registers[addr];
	return addr == fail_addr;
}
uint32_t spmi_reg_write(uint32_t slave, uint16_t addr, uint8_t *value, uint8_t priority)
{
	assert(slave == 0 && priority == 0 && addr == 0x880);
	registers[addr] = *value;
	return 0;
}
int main(void)
{
	/* A charger-only start shuts down only in the enabled variant, and
	 * first drops the charger power-on triggers so it stays off. */
	registers[0x808] = 0x40;
	registers[0x880] = 0xfe;
	kyf31_pon_snapshot();
	kyf31_pon_apply(0, false, false);
	assert(shutdowns == LK2ND_KYF31_PON_POLICY);
	assert(registers[0x880] == (LK2ND_KYF31_PON_POLICY ? 0xa6 : 0xfe));
	shutdowns = 0;
	registers[0x880] = 0xfe;
	/* Escape and explicit recovery always remain reachable. */
	kyf31_pon_apply(0, true, false);
	kyf31_pon_apply(0, false, true);
	assert(!shutdowns);
	assert(registers[0x880] == 0xfe);
	/* A reboot with the cable present boots. */
	registers[0x808] = 0x41;
	kyf31_pon_snapshot();
	assert(!kyf31_pon_apply(0, false, false));
	assert(!shutdowns);
	registers[0x808] = 0x80;
	kyf31_pon_snapshot();
	assert(!kyf31_pon_apply(0, false, false));
	assert(!shutdowns);
	/* A failed read must never shut down or automatically boot a kernel. */
	fail_addr = 0x808;
	kyf31_pon_snapshot();
	assert(kyf31_pon_apply(0, false, false) == !!LK2ND_KYF31_PON_POLICY);
	assert(!shutdowns);
	/* Non-KYF31 devices must not touch the PMIC or apply this policy. */
	memset(&kyf31_pon, 0, sizeof(kyf31_pon));
	compatible = "other,device";
	kyf31_pon_snapshot();
	assert(!kyf31_pon.active);
	assert(!kyf31_pon_apply(0, false, false));
	return 0;
}
