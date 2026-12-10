#include "common.h"
#include "oguz_lcd.h"
#include <stdio.h>
static int levels[64],locked,n;static uint8_t commands[100],payloads[100][4];static size_t sizes[100];static int fail_next;
esp_err_t gpio_config(const gpio_config_t*p){assert(p->pin_bit_mask==((1ULL<<37)|(1ULL<<34)|(1ULL<<33)));return 0;}
int gpio_set_level(int p,int v){levels[p]=v;return 0;}void vTaskDelay(int n){assert(n>0);}
esp_err_t spi_bus_initialize(int h,const spi_bus_config_t*b,int d){assert(h==2&&d==3);assert(b->mosi_io_num==35&&b->sclk_io_num==36&&b->miso_io_num==-1);return 0;}
/* rc40+ LCD SPI 40 MHz; this host assertion used to lag at the rc38 20 MHz. */
esp_err_t spi_bus_add_device(int h,const spi_device_interface_config_t*c,spi_device_handle_t*d){assert(c->mode==3&&c->clock_speed_hz==40000000&&c->spics_io_num==-1&&c->flags==64);*d=(void*)1;return 0;}
esp_err_t spi_device_acquire_bus(spi_device_handle_t d,int t){assert(!locked);locked=1;return 0;}
void spi_device_release_bus(spi_device_handle_t d){assert(locked&&levels[37]);locked=0;}
esp_err_t spi_device_polling_transmit(spi_device_handle_t d,spi_transaction_t*t){assert(locked&&!levels[37]);if(fail_next){fail_next=0;return 123;}const uint8_t*p=t->flags&8?t->tx_data:t->tx_buffer;if(!levels[34]){assert(t->length==8);commands[n++]=p[0];}else{sizes[n-1]=t->length/8;memcpy(payloads[n-1],p,sizes[n-1]>4?4:sizes[n-1]);}return 0;}
int main(void){uint16_t pixels[4800]={0};assert(oguz_lcd_draw(0,0,240,20,pixels)==259);assert(!oguz_lcd_init());
uint8_t expected[]={0,0x11,0x3a,0x36,0x2a,0x2b,0x21,0x13,0x36};assert(n==9&&!memcmp(commands,expected,9));assert(payloads[2][0]==0x55&&payloads[3][0]==0&&payloads[8][0]==0x60);uint8_t range[]={0,0,0,0xf0};assert(!memcmp(payloads[4],range,4)&&!memcmp(payloads[5],range,4));
assert(oguz_lcd_draw(-1,0,240,20,pixels)==258);assert(!oguz_lcd_draw(0,0,240,20,pixels));uint8_t cols[]={0,40,1,23},rows[]={0,53,0,72};assert(commands[9]==0x2a&&commands[10]==0x2b&&commands[11]==0x2c);assert(!memcmp(payloads[9],cols,4)&&!memcmp(payloads[10],rows,4)&&sizes[11]==9600);assert(!locked&&levels[37]);
fail_next=1;assert(oguz_lcd_draw(0,0,240,20,pixels)==123);assert(!locked&&levels[37]);assert(!oguz_lcd_enable());assert(commands[n-1]==0x29);puts("PASS: actual HAL init commands/data, RGB565, MADCTL, manual CS, polling, NO_DUMMY, window offsets, payload length, bounds and error bus release. No physical test.");}
