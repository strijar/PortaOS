#include "apps/dmr_voice/ambe_fec.h"
#include "apps/dmr_voice/frames.hpp"
#include <cassert>
#include <cstring>

int main() {
    const uint8_t expected[][7] = {
        {0xf8,  0xf4, 0x15, 0xdb, 0xac, 0x50, 0x80},
        { 0xf8, 0xf4, 0x95, 0xdb, 0x8c, 0x45, 0x80},
        { 0xf8, 0xfc, 0x05, 0x2b, 0x8c, 0x59, 0x80},
        { 0xa5, 0x46, 0x99, 0x03, 0xb7, 0x26, 0x00},
        { 0xb6, 0x44, 0xb8, 0x14, 0x89, 0x2d, 0x80},
        { 0xb6, 0x3c, 0xe0, 0x28, 0x23, 0xa1, 0x00}
    };
    uint8_t codec[7], frame[9];

    for (unsigned i = 0; i < DmrFrameCount; ++i) {
        assert(dmr_ambe_decode(dmr_frames[i], codec) == 0);
        assert(!std::memcmp(codec, expected[i], sizeof(codec)));

        // Three errors in protected Golay A are corrected; four are rejected.
        std::memcpy(frame, dmr_frames[i], sizeof(frame));
        frame[0] ^= 0x88;
        frame[1] ^= 0x80;
        assert(dmr_ambe_decode(frame, codec) == 3);
        assert(!std::memcmp(codec, expected[i], sizeof(codec)));
        frame[1] ^= 0x08;
        assert(dmr_ambe_decode(frame, codec) == -1);

        // Protected B bit 25 is corrected. Unprotected C bit 46 is not.
        std::memcpy(frame, dmr_frames[i], sizeof(frame));
        frame[3] ^= 0x40;
        assert(dmr_ambe_decode(frame, codec) == 1);
        assert(!std::memcmp(codec, expected[i], sizeof(codec)));
        std::memcpy(frame, dmr_frames[i], sizeof(frame));
        frame[5] ^= 0x02;
        assert(dmr_ambe_decode(frame, codec) == 0);
        assert(std::memcmp(codec, expected[i], sizeof(codec)));
    }
}
