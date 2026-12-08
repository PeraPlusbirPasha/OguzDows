#pragma once
#include "esp_err.h"
/* Reconstructed from rc19's SPI HAL, not recovered original source. */
esp_err_t oguz_lcd_init(void);
esp_err_t oguz_lcd_draw(int x1,int y1,int x2,int y2,const void *pixels);
esp_err_t oguz_lcd_enable(void);
