/* rc19 Bruce-style ST7789 transport reconstruction.
 * Reference SHA256 a51bd3c61e72758b604c2492a7a7ce3eb3d6bb065c5176e1f1ba1bf421bf4129.
 * Init disassembly 0x420279a4..0x42027bd4; draw 0x42027c70.
 * No esp_lcd panel defaults, queued DMA callbacks, or hardware CS toggling.
 */
#include "oguz_lcd.h"
#include "oguz_cardputer_adv.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <string.h>
static spi_device_handle_t dev;
static void pause_ms(unsigned ms) { vTaskDelay(pdMS_TO_TICKS(ms)?pdMS_TO_TICKS(ms):1); }
static esp_err_t bytes(const void *data,size_t size) {
    if (!size) return ESP_OK;
    spi_transaction_t t={.length=size*8};
    if (size<=4) {t.flags=SPI_TRANS_USE_TXDATA;memcpy(t.tx_data,data,size);}
    else t.tx_buffer=data;
    return spi_device_polling_transmit(dev,&t);
}
static esp_err_t command_locked(uint8_t command,const void *data,size_t size) {
    gpio_set_level(OGUZ_LCD_PIN_DC,0);
    esp_err_t e=bytes(&command,1);
    if(e==ESP_OK && size) {gpio_set_level(OGUZ_LCD_PIN_DC,1);e=bytes(data,size);}
    return e;
}
static esp_err_t command(uint8_t c,const void *data,size_t size) {
    esp_err_t e=spi_device_acquire_bus(dev,portMAX_DELAY);
    if(e!=ESP_OK)return e;
    gpio_set_level(OGUZ_LCD_PIN_CS,0);
    e=command_locked(c,data,size);
    gpio_set_level(OGUZ_LCD_PIN_CS,1);
    spi_device_release_bus(dev);
    return e;
}
esp_err_t oguz_lcd_init(void) {
    gpio_config_t pins={.pin_bit_mask=(1ULL<<OGUZ_LCD_PIN_CS)|(1ULL<<OGUZ_LCD_PIN_DC)|(1ULL<<OGUZ_LCD_PIN_RESET),.mode=GPIO_MODE_OUTPUT};
    esp_err_t e=gpio_config(&pins);if(e!=ESP_OK)return e;
    gpio_set_level(OGUZ_LCD_PIN_CS,1);gpio_set_level(OGUZ_LCD_PIN_RESET,1);
    spi_bus_config_t bus={.mosi_io_num=OGUZ_LCD_PIN_MOSI,.miso_io_num=-1,.sclk_io_num=OGUZ_LCD_PIN_SCLK,.quadwp_io_num=-1,.quadhd_io_num=-1,.max_transfer_sz=65536};
    e=spi_bus_initialize(OGUZ_LCD_SPI_HOST,&bus,SPI_DMA_CH_AUTO);if(e!=ESP_OK)return e;
    spi_device_interface_config_t cfg={.clock_speed_hz=20000000,.mode=3,.spics_io_num=-1,.queue_size=1,.flags=SPI_DEVICE_NO_DUMMY};
    e=spi_bus_add_device(OGUZ_LCD_SPI_HOST,&cfg,&dev);if(e!=ESP_OK)return e;
#define SEND(c,p,n) do {e=command(c,p,n);if(e!=ESP_OK)return e;} while(0)
    SEND(0x00,NULL,0);
    gpio_set_level(OGUZ_LCD_PIN_RESET,1);pause_ms(5);
    gpio_set_level(OGUZ_LCD_PIN_RESET,0);pause_ms(20);
    gpio_set_level(OGUZ_LCD_PIN_RESET,1);pause_ms(150);
    SEND(0x11,NULL,0);pause_ms(255);
    const uint8_t rgb565=0x55,base_madctl=0x00,landscape=0x60;
    const uint8_t range[]={0x00,0x00,0x00,0xf0};
    SEND(0x3a,&rgb565,1);pause_ms(10);
    SEND(0x36,&base_madctl,1);
    SEND(0x2a,range,4);SEND(0x2b,range,4);
    SEND(0x21,NULL,0);pause_ms(10);
    SEND(0x13,NULL,0);pause_ms(10);
    SEND(0x36,&landscape,1);
#undef SEND
    /* rc19 deliberately enables DISPON only after clearing GRAM. */
    ESP_LOGI("oguz_lcd","rc19 Bruce SPI HAL reconstructed: manual CS, NO_DUMMY, polling, MADCTL60");
    return ESP_OK;
}
esp_err_t oguz_lcd_draw(int x1,int y1,int x2,int y2,const void *pixels) {
    if(!dev)return ESP_ERR_INVALID_STATE;
    if(!pixels||x1<0||y1<0||x2<=x1||y2<=y1||x2>240||y2>135)return ESP_ERR_INVALID_ARG;
    int xe=x2-1+40,ye=y2-1+53;int xs=x1+40,ys=y1+53;
    const uint8_t cols[]={(uint8_t)(xs>>8),(uint8_t)xs,(uint8_t)(xe>>8),(uint8_t)xe};
    const uint8_t rows[]={(uint8_t)(ys>>8),(uint8_t)ys,(uint8_t)(ye>>8),(uint8_t)ye};
    esp_err_t e=spi_device_acquire_bus(dev,portMAX_DELAY);if(e!=ESP_OK)return e;
    gpio_set_level(OGUZ_LCD_PIN_CS,0);
    e=command_locked(0x2a,cols,4);
    if(e==ESP_OK)e=command_locked(0x2b,rows,4);
    if(e==ESP_OK)e=command_locked(0x2c,NULL,0);
    if(e==ESP_OK){gpio_set_level(OGUZ_LCD_PIN_DC,1);e=bytes(pixels,(x2-x1)*(y2-y1)*2);}
    gpio_set_level(OGUZ_LCD_PIN_CS,1);spi_device_release_bus(dev);
    /* Enable once, after first successful full caller-provided stripe. */
    return e;
}
esp_err_t oguz_lcd_enable(void) {esp_err_t e=command(0x29,NULL,0);if(e==ESP_OK)pause_ms(20);return e;}
