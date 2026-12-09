"""Real storage C source with fake GPIO/SDSPI, not physical microSD acceptance."""
import subprocess
import tempfile
import unittest
from pathlib import Path
from support import ROOT

COMMON=r'''
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_ARG 258
#define ESP_ERR_INVALID_STATE 259
#define ESP_ERR_INVALID_SIZE 260
#define ESP_ERR_NOT_FOUND 261
#define ESP_ERR_NO_MEM 257
#define ESP_ERR_TIMEOUT 263
#define SPI2_HOST 1
#define SDSPI_DEFAULT_DMA 3
#define GPIO_MODE_OUTPUT 1
#define GPIO_PULLUP_ENABLE 1
#define GPIO_PULLDOWN_DISABLE 0
#define GPIO_INTR_DISABLE 0
#define GPIO_PULLUP_ONLY 1
#define pdMS_TO_TICKS(x) (x)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
typedef struct {uint64_t pin_bit_mask;int mode,pull_up_en,pull_down_en,intr_type;} gpio_config_t;
typedef struct {int mosi_io_num,miso_io_num,sclk_io_num,quadwp_io_num,quadhd_io_num,max_transfer_sz;} spi_bus_config_t;
typedef struct {int slot;uint32_t max_freq_khz;} sdmmc_host_t;
typedef struct {int gpio_cs,host_id;} sdspi_device_config_t;
typedef struct {bool format_if_mount_failed;int max_files,allocation_unit_size;bool disk_status_check_enable,use_one_fat;} esp_vfs_fat_sdmmc_mount_config_t;
typedef struct {struct {char name[24];} cid;struct {uint64_t capacity;uint32_t sector_size;} csd;} sdmmc_card_t;
#define SDSPI_HOST_DEFAULT() ((sdmmc_host_t){0})
#define SDSPI_DEVICE_CONFIG_DEFAULT() ((sdspi_device_config_t){0})
esp_err_t gpio_config(const gpio_config_t*);
esp_err_t gpio_set_level(int,int);
esp_err_t gpio_set_pull_mode(int,int);
void vTaskDelay(int);
esp_err_t spi_bus_initialize(int,const spi_bus_config_t*,int);
esp_err_t esp_vfs_fat_sdspi_mount(const char*,const sdmmc_host_t*,const sdspi_device_config_t*,const esp_vfs_fat_sdmmc_mount_config_t*,sdmmc_card_t**);
esp_err_t esp_vfs_fat_sdcard_unmount(const char*,sdmmc_card_t*);
esp_err_t esp_vfs_fat_info(const char*,uint64_t*,uint64_t*);
const char *esp_err_to_name(int);
'''
HARNESS=r'''
#define _DEFAULT_SOURCE
#include "common.h"
#include "oguz_storage.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
static int calls,unmounts,delays,scenario,frequencies[4];
static sdmmc_card_t card={.cid={"HOST"},.csd={100000,512}};
const char *esp_err_to_name(int err){(void)err;return "host-fake";}
esp_err_t gpio_config(const gpio_config_t *c){assert(c->pin_bit_mask==(1ULL<<12));return scenario==5?ESP_FAIL:ESP_OK;}
esp_err_t gpio_set_level(int pin,int level){assert(pin==12&&level==1);return ESP_OK;}
esp_err_t gpio_set_pull_mode(int pin,int mode){assert((pin==39||pin==14)&&mode==GPIO_PULLUP_ONLY);return ESP_OK;}
void vTaskDelay(int n){assert(n==80);delays++;}
esp_err_t spi_bus_initialize(int h,const spi_bus_config_t *c,int d){assert(h==1&&c->mosi_io_num==14&&c->miso_io_num==39&&c->sclk_io_num==40&&d==3);return scenario==4?ESP_ERR_INVALID_STATE:ESP_OK;}
esp_err_t esp_vfs_fat_sdspi_mount(const char *root,const sdmmc_host_t *h,const sdspi_device_config_t *s,const esp_vfs_fat_sdmmc_mount_config_t *m,sdmmc_card_t **out){
 assert(!strcmp(root,TEST_SD_ROOT));assert(h->slot==1&&s->gpio_cs==12&&s->host_id==1);assert(!m->format_if_mount_failed);assert(calls<4);frequencies[calls++]=(int)h->max_freq_khz;
 if(scenario==3)return ESP_ERR_NO_MEM;
 if(scenario==2)return ESP_FAIL;
 if(scenario==1&&calls<3)return ESP_ERR_TIMEOUT;
 *out=&card;return ESP_OK;
}
esp_err_t esp_vfs_fat_sdcard_unmount(const char *p,sdmmc_card_t *c){assert(!strcmp(p,TEST_SD_ROOT)&&c==&card);unmounts++;return ESP_OK;}
esp_err_t esp_vfs_fat_info(const char *p,uint64_t *t,uint64_t *f){assert(!strcmp(p,TEST_SD_ROOT));*t=8000000;*f=6000000;return ESP_OK;}
struct dirent *storage_test_readdir(DIR *d){struct dirent *ent=readdir(d);if(ent)ent->d_type=DT_UNKNOWN;return ent;}
int main(int argc,char **argv){assert(argc==2);scenario=atoi(argv[1]);int err=oguz_storage_mount();oguz_storage_info_t info;oguz_storage_get_info(&info);
 if(scenario==1){assert(err==ESP_OK&&calls==3&&delays==2&&info.clock_khz==4000&&info.mount_attempts==3);assert(frequencies[0]==20000&&frequencies[1]==10000&&frequencies[2]==4000);}
 else if(scenario==2){assert(err==ESP_FAIL&&calls==3&&!info.mounted&&info.last_error==ESP_FAIL);}
 else if(scenario==3){assert(err==ESP_ERR_NO_MEM&&calls==1&&!delays);}
 else if(scenario==4){assert(err==ESP_ERR_INVALID_STATE&&!calls);}
 else if(scenario==5){assert(err==ESP_FAIL&&!calls);}
 else {assert(err==ESP_OK&&calls==1&&info.mounted&&info.free_bytes==6000000&&info.total_bytes==8000000);
   assert(oguz_storage_mount()==ESP_OK&&calls==1);
   assert(oguz_storage_remount()==ESP_OK&&calls==2&&unmounts==1);
   oguz_file_entry_t notes[4];size_t count=oguz_storage_list_notes(notes,4);assert(count==2);
   assert(strstr(notes[0].path,"/oguz/notlar/"));
   assert(oguz_storage_browser_path(TEST_SD_ROOT));
   assert(!oguz_storage_browser_path(TEST_SD_ROOT "/../outside"));
   assert(!oguz_storage_browser_path(TEST_SD_ROOT "-other"));
   assert(!oguz_storage_browser_path(TEST_SD_ROOT "/oguz//notlar"));
   oguz_browser_entry_t files[12];bool more=false;
   size_t first=oguz_storage_browse(TEST_SD_ROOT,0,files,12,&more);
   assert(first==12&&more);
   size_t second=oguz_storage_browse(TEST_SD_ROOT,12,files,12,&more);
   assert(second==4&&!more);
   assert(oguz_storage_browse(TEST_SD_ROOT "/../outside",0,files,12,&more)==0);
   char text[OGUZ_NOTE_MAX_BYTES+1];size_t got=0;
   assert(oguz_storage_read_text(TEST_SD_ROOT "/browser.txt",text,sizeof(text),&got)==ESP_OK);
   assert(got==11&&!strcmp(text,"ilk sürüm"));
   assert(oguz_storage_save_text(TEST_SD_ROOT "/browser.txt","yeni Türkçe not",17)==ESP_OK);
   assert(oguz_storage_read_text(TEST_SD_ROOT "/browser.txt",text,sizeof(text),&got)==ESP_OK);
   assert(got==17&&!strcmp(text,"yeni Türkçe not"));
   assert(oguz_storage_save_text(TEST_SD_ROOT "/oguz/notlar/folder.txt","x",1)==ESP_ERR_INVALID_ARG);
   assert(oguz_storage_save_text(TEST_SD_ROOT "/../outside.txt","x",1)==ESP_ERR_INVALID_ARG);
   assert(oguz_storage_read_text(TEST_SD_ROOT "/../outside.txt",text,sizeof(text),&got)==ESP_ERR_INVALID_ARG);
 }
 printf("storage fake scenario %d passed\n",scenario);return 0;
}
'''
class StorageRecoveryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory();cls.addClassCleanup(cls.tmp.cleanup)
        cls.root=Path(cls.tmp.name);stubs=cls.root/'stubs';stubs.mkdir()
        (stubs/'common.h').write_text(COMMON)
        for header in ['esp_err.h','driver/gpio.h','freertos/FreeRTOS.h','freertos/task.h','driver/sdmmc_host.h','driver/sdspi_host.h','driver/spi_master.h','esp_log.h','esp_vfs_fat.h','sdmmc_cmd.h']:
            p=stubs/header;p.parent.mkdir(parents=True,exist_ok=True);p.write_text('#include "common.h"\n')
        (stubs/'oguz_cardputer_adv.h').write_text('#include "'+str(ROOT/'cardputer/main/include/oguz_cardputer_adv.h')+'"\n#undef OGUZ_SD_MOUNT_POINT\n#define OGUZ_SD_MOUNT_POINT TEST_SD_ROOT\n')
        (cls.root/'source.c').write_text('#define _DEFAULT_SOURCE\n#define readdir storage_test_readdir\n#include "'+str(ROOT/'cardputer/main/oguz_storage.c')+'"\n')
        (cls.root/'harness.c').write_text(HARNESS)
        cls.sd=cls.root/'card';(cls.sd/'oguz/notlar').mkdir(parents=True)
        (cls.sd/'oguz/notlar/Uzun Türkçe not.txt').write_text('merhaba')
        (cls.sd/'oguz/notlar/bos.txt').write_bytes(b'')
        (cls.sd/'oguz/notlar/folder.txt').mkdir()
        (cls.sd/'browser.txt').write_text('ilk sürüm',encoding='utf-8')
        for i in range(14):(cls.sd/f'file-{i:02d}.bin').write_bytes(b'x')
        (cls.sd/'outside-link').symlink_to(cls.root,target_is_directory=True)
        cls.binary=cls.root/'test'
        subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-variable','-I'+str(stubs),'-I'+str(ROOT/'cardputer/main/include'),'-DTEST_SD_ROOT="'+str(cls.sd)+'"',str(cls.root/'source.c'),str(ROOT/'cardputer/main/oguz_path.c'),str(cls.root/'harness.c'),'-o',str(cls.binary)],check=True)
    def test_gpio_bus_mount_retry_errors_and_files(self):
        for scenario in range(6):
            with self.subTest(scenario=scenario):subprocess.run([str(self.binary),str(scenario)],check=True,capture_output=True)
    def test_utf8_long_filename_defaults_and_no_format(self):
        defaults=(ROOT/'cardputer/sdkconfig.defaults').read_text()
        for setting in ['CONFIG_FATFS_LFN_HEAP=y','CONFIG_FATFS_MAX_LFN=96','CONFIG_FATFS_API_ENCODING_UTF_8=y']:self.assertIn(setting,defaults)
        self.assertIn('.format_if_mount_failed = false',(ROOT/'cardputer/main/oguz_storage.c').read_text())
