/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef TEST_PM8X41_H
#define TEST_PM8X41_H
#include <stdint.h>
uint32_t spmi_reg_read(uint32_t slave, uint16_t addr, uint8_t *value, uint8_t priority);
uint32_t spmi_reg_write(uint32_t slave, uint16_t addr, uint8_t *value, uint8_t priority);
#endif
