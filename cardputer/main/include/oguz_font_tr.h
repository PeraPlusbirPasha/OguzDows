#pragma once

#include "lvgl.h"

/*
 * Turkish/Latin-1 14 px font paired with LVGL's built-in lv_font_montserrat_14.
 * Non-ASCII codepoints come from OFL Montserrat-Medium; ASCII and UI symbols
 * resolve through `.fallback = &lv_font_montserrat_14`.
 */
LV_FONT_DECLARE(oguz_font_tr_14);

extern const lv_font_t oguz_font_tr_10;
