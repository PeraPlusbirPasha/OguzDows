#pragma once

/*
 * M5Stack Cardputer ADV (SKU K132-Adv, Stamp-S3A / ESP32-S3FN8, 8 MiB flash,
 * no PSRAM) hardware map.
 *
 * Cross-checked against M5Stack's official Cardputer-Adv documentation
 * (docs.m5stack.com/en/core/Cardputer-Adv, updated 2026-12-02), M5Unified
 * board_M5CardputerADV tables and M5Cardputer-UserDemo (CardputerADV branch).
 *
 * Standard Cardputer v1.1 uses a 74HC138 GPIO keyboard and AW88298/SPM1423
 * audio; it is NOT electrically compatible with this profile.
 */
#define OGUZ_BOARD_NAME "M5Stack Cardputer ADV"
#define OGUZ_BOARD_ID "m5stack-cardputer-adv"

/* ST7789V2 1.14" LCD: native 135x240, landscape logical 240x135 on SPI3. */
#define OGUZ_LCD_WIDTH 240
#define OGUZ_LCD_HEIGHT 135
#define OGUZ_LCD_SPI_HOST SPI3_HOST
#define OGUZ_LCD_NATIVE_WIDTH 135
#define OGUZ_LCD_NATIVE_HEIGHT 240
#define OGUZ_LCD_OFFSET_X 40
#define OGUZ_LCD_OFFSET_Y 53
#define OGUZ_LCD_PIN_SCLK 36
#define OGUZ_LCD_PIN_MOSI 35
#define OGUZ_LCD_PIN_DC 34
#define OGUZ_LCD_PIN_CS 37
#define OGUZ_LCD_PIN_RESET 33
/* GPIO38 drives LCD backlight AND the Stamp-S3A RGB LED power switch. */
#define OGUZ_LCD_PIN_BACKLIGHT 38
#define OGUZ_BACKLIGHT_PWM_HZ 1000
#define OGUZ_BACKLIGHT_PWM_BITS 8
#define OGUZ_RGB_POWER_PIN 38

/* Internal I2C bus shared by TCA8418 (0x34), ES8311 (0x18) and BMI270 (0x68). */
#define OGUZ_I2C_PORT I2C_NUM_1
#define OGUZ_I2C_PIN_SDA 8
#define OGUZ_I2C_PIN_SCL 9
#define OGUZ_I2C_FREQ_HZ 400000

/* TCA8418RTWR 7x8 keypad controller, active-low INT on GPIO11. */
#define OGUZ_KEYBOARD_I2C_ADDRESS 0x34
#define OGUZ_KEYBOARD_PIN_INTERRUPT 11

/* ES8311 codec + NS4150B amplifier; no dedicated MCLK pin (MCLK=BCLK). */
#define OGUZ_AUDIO_CODEC_I2C_ADDRESS 0x18
#define OGUZ_AUDIO_I2S_PORT I2S_NUM_1
#define OGUZ_AUDIO_I2S_BCLK 41
#define OGUZ_AUDIO_I2S_WS 43
#define OGUZ_AUDIO_I2S_SPEAKER_OUT 42
#define OGUZ_AUDIO_I2S_MIC_IN 46

/* Bosch BMI270 6-axis IMU on the internal I2C bus. */
#define OGUZ_IMU_I2C_ADDRESS 0x68

/* 1500 mAh LiPo battery: 1/2 voltage divider into ADC1 channel 9 (GPIO10). */
#define OGUZ_BATTERY_PIN 10
#define OGUZ_BATTERY_ADC_UNIT ADC_UNIT_1
#define OGUZ_BATTERY_ADC_CHANNEL ADC_CHANNEL_9
#define OGUZ_BATTERY_DIVIDER_NUM 2
#define OGUZ_BATTERY_DIVIDER_DEN 1

/* microSD slot on SDSPI (SPI2 host); independent from the LCD SPI3 bus. */
#define OGUZ_SD_SPI_HOST SPI2_HOST
#define OGUZ_SD_PIN_MISO 39
#define OGUZ_SD_PIN_MOSI 14
#define OGUZ_SD_PIN_SCLK 40
#define OGUZ_SD_PIN_CS 12
#define OGUZ_SD_MOUNT_POINT "/sdcard"

/* Infrared emitter (active-high through transistor) and front G0 button. */
#define OGUZ_IR_PIN_TX 44
#define OGUZ_BUTTON_PIN_G0 0

/* Presentation identity shown in the status bar and the boot log. */
#define OGUZ_CEP_PRODUCT "OğuzDows v1.0"
#define OGUZ_CEP_CHANNEL "Hazır · rc38"
