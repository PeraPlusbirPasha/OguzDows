#include "oguz_ir_nec.h"

size_t oguz_ir_nec_encode(uint16_t address, uint8_t command, bool extended_address,
                          oguz_ir_pair_t *out, size_t capacity) {
    if (!out || capacity < OGUZ_IR_NEC_PAIR_COUNT) return 0;
    size_t n = 0;
    out[n++] = (oguz_ir_pair_t){.duration0 = 9000, .level0 = true, .duration1 = 4500, .level1 = false};

    uint8_t bytes[4];
    if (extended_address) {
        bytes[0] = (uint8_t)(address & 0xffu);
        bytes[1] = (uint8_t)((address >> 8) & 0xffu);
    } else {
        bytes[0] = (uint8_t)(address & 0xffu);
        bytes[1] = (uint8_t)~(address & 0xffu);
    }
    bytes[2] = command;
    bytes[3] = (uint8_t)~command;

    for (unsigned b = 0; b < 4; ++b) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            const bool one = ((bytes[b] >> bit) & 1u) != 0;
            out[n++] = (oguz_ir_pair_t){
                .duration0 = 560, .level0 = true,
                .duration1 = one ? 1690 : 560, .level1 = false,
            };
        }
    }
    out[n++] = (oguz_ir_pair_t){.duration0 = 560, .level0 = true, .duration1 = 20000, .level1 = false};
    return n;
}
