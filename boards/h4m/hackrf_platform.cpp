// Board selection adapter for the existing PortaOS pre-r6 target.
// This is a fixed build profile, not a hardware detection implementation.

extern "C" {

#include "platform_detect.h"

board_id_t detected_platform(void) {
    return BOARD_ID_HACKRF1_OG;
}
}
