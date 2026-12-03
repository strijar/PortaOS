#pragma once

#include "system/dsp_abi.hpp"

namespace portaos {

// Resident Thread/MSP caller has IRQs masked. Payload runs on PSP with IRQs
// enabled; return masks them again before park checks and RAM release.

int32_t dsp_call(uint32_t entry, uint32_t stack, const DspContext *context) noexcept;

}
