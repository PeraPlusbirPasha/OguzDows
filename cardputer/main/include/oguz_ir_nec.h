#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* NEC IR timing in microseconds (38 kHz carrier on GPIO44). */
#define OGUZ_IR_NEC_PAIR_COUNT 34
#define OGUZ_IR_NEC_TICK_US 1

typedef struct {
    uint16_t duration0;
    bool level0;
    uint16_t duration1;
    bool level1;
} oguz_ir_pair_t;

/* Build a 32-bit NEC frame (address, ~address, command, ~command) in 1 us ticks. */
size_t oguz_ir_nec_encode(uint16_t address, uint8_t command, bool extended_address,
                          oguz_ir_pair_t *out, size_t capacity);
