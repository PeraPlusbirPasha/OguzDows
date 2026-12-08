#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_INVALID_STATE 259
#define ESP_ERR_INVALID_ARG 258
#define GPIO_MODE_OUTPUT 1
#define SPI3_HOST 2
#define SPI_DMA_CH_AUTO 3
#define SPI_DEVICE_NO_DUMMY 64
#define SPI_TRANS_USE_TXDATA 8
#define portMAX_DELAY (-1)
#define pdMS_TO_TICKS(x) (x)
#define ESP_LOGI(...) ((void)0)
typedef void *spi_device_handle_t;
typedef struct {uint64_t pin_bit_mask;int mode;} gpio_config_t;
typedef struct {int mosi_io_num,miso_io_num,sclk_io_num,quadwp_io_num,quadhd_io_num,max_transfer_sz;} spi_bus_config_t;
typedef struct {int clock_speed_hz,mode,spics_io_num,queue_size,flags;} spi_device_interface_config_t;
typedef struct {size_t length;int flags;uint8_t tx_data[4];const void *tx_buffer;} spi_transaction_t;
esp_err_t gpio_config(const gpio_config_t*);int gpio_set_level(int,int);void vTaskDelay(int);
esp_err_t spi_bus_initialize(int,const spi_bus_config_t*,int);esp_err_t spi_bus_add_device(int,const spi_device_interface_config_t*,spi_device_handle_t*);
esp_err_t spi_device_acquire_bus(spi_device_handle_t,int);void spi_device_release_bus(spi_device_handle_t);
esp_err_t spi_device_polling_transmit(spi_device_handle_t,spi_transaction_t*);
