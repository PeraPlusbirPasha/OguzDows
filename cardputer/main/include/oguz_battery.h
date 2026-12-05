#pragma once

#include <stdbool.h>
#include <stdint.h>

/*
 * Single-cell LiPo open-circuit approximation for status indication only.
 * Cardputer ADV has no fuel-gauge IC (voltage divider on GPIO10, ratio 2.0),
 * so percentage is an estimate and charging state cannot be proven from ADC.
 */
static inline uint8_t oguz_battery_percent(uint16_t millivolts) {
    static const struct { uint16_t mv; uint8_t pct; } curve[] = {
        {3300, 0}, {3450, 3}, {3550, 8}, {3650, 18}, {3720, 32},
        {3800, 48}, {3880, 63}, {3960, 77}, {4050, 89}, {4150, 97}, {4200, 100},
    };
    const unsigned count = sizeof(curve) / sizeof(curve[0]);
    if (millivolts <= curve[0].mv) return 0;
    if (millivolts >= curve[count - 1].mv) return 100;
    for (unsigned i = 1; i < count; ++i) {
        if (millivolts <= curve[i].mv) {
            const uint32_t span_mv = curve[i].mv - curve[i - 1].mv;
            const uint32_t span_pct = curve[i].pct - curve[i - 1].pct;
            return (uint8_t)(curve[i - 1].pct +
                             ((uint32_t)(millivolts - curve[i - 1].mv) * span_pct) / span_mv);
        }
    }
    return 100;
}

static inline bool oguz_battery_is_low(uint16_t millivolts) {
    return millivolts > 2500 && millivolts < 3500;
}

static inline bool oguz_battery_is_plausible(uint16_t millivolts) {
    /* Below 2.5 V usually means USB-powered floating divider or missing cell. */
    return millivolts >= 3000 && millivolts <= 4500;
}

static inline int oguz_wifi_bars(int rssi_dbm, bool connected) {
    if (!connected) return 0;
    if (rssi_dbm >= -55) return 4;
    if (rssi_dbm >= -67) return 3;
    if (rssi_dbm >= -78) return 2;
    return 1;
}
