/* Additional bounds for the pinned upstream RAM linker script.
 * This script adds assertions only: the upstream layout and startup remain intact.
 */

ASSERT(ADDR(.text) == 0, "HackRF must use the M4 shadow alias")
/* ld expressions use the code address; payload.cmake checks the Thumb vector. */
ASSERT(reset_handler >= 0x400 && reset_handler < SIZEOF(.text), "HackRF reset outside text")
ASSERT(LOADADDR(.m0_text) + SIZEOF(.m0_text) <= 0x10000, "HackRF code overlaps USB bulk buffer")
ASSERT(_data == 0x10080000 && _ebss <= 0x10086000, "HackRF data overlaps reserved stack")
ASSERT(_stack == 0x10087fe0, "HackRF stack/IAP reserve changed")
ASSERT(SIZEOF(.m0_text) > 0 && SIZEOF(.m0_text) <= 0x7000, "HackRF M0 image does not fit AHB0")
ASSERT(usb_bulk_buffer == 0x10010000 && usb_samp_buffer == 0x20008000, "HackRF USB buffers moved")
ASSERT(m0_state == 0x20007000, "HackRF core mailbox moved")
