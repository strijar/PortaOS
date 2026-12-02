// Test-only MMIO redirection for the unmodified upstream SGPIO C driver.
#pragma once

#include <libopencm3/cm3/common.h>

volatile uint32_t *portaos_oracle_mmio(uintptr_t address);
#undef MMIO32
#define MMIO32(address) (*portaos_oracle_mmio(address))
