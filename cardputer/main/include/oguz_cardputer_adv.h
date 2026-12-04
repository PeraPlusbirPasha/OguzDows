#pragma once

/*
 * M5Stack Cardputer ADV reference profile.
 * Confirm against the connected unit before a production release; this file is
 * intentionally the only hardware map the generic shell includes.
 */
#define OGUZ_BOARD_NAME "M5Stack Cardputer ADV"
#define OGUZ_LCD_WIDTH 240
#define OGUZ_LCD_HEIGHT 135
#define OGUZ_LCD_SPI_HOST SPI3_HOST
#define OGUZ_LCD_NATIVE_WIDTH 135
#define OGUZ_LCD_NATIVE_HEIGHT 240
#define OGUZ_LCD_OFFSET_X 52
#define OGUZ_LCD_OFFSET_Y 40
#define OGUZ_LCD_PIN_SCLK 36
#define OGUZ_LCD_PIN_MOSI 35
#define OGUZ_LCD_PIN_DC 34
#define OGUZ_LCD_PIN_CS 37
#define OGUZ_LCD_PIN_RESET 33
#define OGUZ_LCD_PIN_BACKLIGHT 38
#define OGUZ_I2C_PORT I2C_NUM_1
#define OGUZ_I2C_PIN_SDA 8
#define OGUZ_I2C_PIN_SCL 9
#define OGUZ_KEYBOARD_I2C_ADDRESS 0x34
#define OGUZ_KEYBOARD_PIN_INTERRUPT 11
#define OGUZ_AUDIO_I2S_BCLK 41
#define OGUZ_AUDIO_I2S_WS 43
#define OGUZ_AUDIO_I2S_SPEAKER_OUT 42
#define OGUZ_AUDIO_I2S_MIC_IN 46
#define OGUZ_SD_PIN_MISO 39
#define OGUZ_SD_PIN_MOSI 14
#define OGUZ_SD_PIN_SCLK 40
#define OGUZ_SD_PIN_CS 12
