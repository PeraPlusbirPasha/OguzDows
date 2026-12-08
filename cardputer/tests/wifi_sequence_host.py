"""Compile exact production wait_for_wifi against deterministic IDF event stubs.
Tests sequencing only, not RF/ESP32 hardware behavior. Run from any cwd.
"""
from pathlib import Path
import subprocess,tempfile
r=Path(__file__).resolve().parents[1]
s=(r/'main/oguz_net.c').read_text();a=s.index('static bool wait_for_wifi(');b=s.index('/* Follow at most',a);body=s[a:b]
stubs=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "oguz_wifi_flow.h"
typedef int esp_err_t;typedef unsigned EventBits_t;
#define ESP_OK 0
#define ESP_ERR_TIMEOUT 1
#define WIFI_CONNECTED_BIT 1u
#define WIFI_FAILED_BIT 2u
#define WIFI_ASSOCIATED_BIT 16u
#define WIFI_DISCONNECT_ACK_BIT 32u
#define WIFI_FENCE_BIT 64u
#define WIFI_DONE_BITS 3u
#define OGUZ_WIFI_CONNECTED 2
#define OGUZ_WIFI_CONNECTING 1
#define OGUZ_WIFI_FAILED 3
#define OGUZ_NET_CONTROL 9
#define WIFI_PS_NONE 0
#define WIFI_IF_STA 0
#define WIFI_BW_HT20 0
#define WIFI_ALL_CHANNEL_SCAN 0
#define WIFI_AUTH_WPA_PSK 1
#define WIFI_AUTH_OPEN 0
#define WPA3_SAE_PWE_BOTH 0
#define pdFALSE 0
#define pdMS_TO_TICKS(x) (x)
#define taskENTER_CRITICAL(x) ((void)0)
#define taskEXIT_CRITICAL(x) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
typedef struct{int unused;}wifi_ap_record_t;
typedef struct{struct{unsigned char ssid[32],password[64],bssid[6];unsigned scan_method,failure_retry_cnt,listen_interval,channel,sae_pwe_h2e;bool bssid_set;struct{int authmode;}threshold;struct{bool capable,required;}pmf_cfg;}sta;}wifi_config_t;
typedef int esp_netif_dhcp_status_t;
#define ESP_NETIF_DHCP_STARTED 1
static struct{int wifi;uint8_t connect_attempt;char ip[16],message[128];uint16_t disconnect_reason;}s_status;
static oguz_wifi_flow_t s_join;
static char s_target_ssid[33]="TEST",s_target_pass[65]="abc;,./123";
static uint8_t s_target_channel=13,s_target_bssid[6]={1,2,3,4,5,6};
static bool s_target_pinned=true,s_scanning;
static int s_wifi_events,s_netif;
static unsigned bits,attempt,sets,delays,barriers,dhcp_starts;static int outcome[2],fence_error;static bool associated;
static bool ensure_wifi_started(void){return true;}
static void xEventGroupClearBits(int g,unsigned mask){(void)g;bits&=~mask;}
static esp_err_t esp_wifi_scan_stop(void){return ESP_OK;}
static esp_err_t esp_wifi_sta_get_ap_info(wifi_ap_record_t *p){(void)p;return associated?0:1;}
static esp_err_t esp_wifi_disconnect(void){assert(s_join.phase==OGUZ_JOIN_RESET);associated=false;bits|=WIFI_DISCONNECT_ACK_BIT;assert(!oguz_wifi_flow_disconnected(&s_join,8));return 0;}
static esp_err_t esp_event_post(int base,int id,void *d,int len,int wait){(void)base;(void)id;(void)d;(void)len;(void)wait;barriers++;if(fence_error)return 1;bits|=WIFI_FENCE_BIT;return 0;}
static void vTaskDelay(int ms){assert(ms==10);delays++;}
static esp_err_t esp_wifi_set_ps(int mode){(void)mode;return 0;}
static esp_err_t esp_wifi_set_bandwidth(int i,int w){(void)i;(void)w;return 0;}
static esp_err_t esp_wifi_set_config(int i,wifi_config_t *c){(void)i;sets++;assert(!memcmp(c->sta.ssid,"TEST",4));assert(!strcmp((char*)c->sta.password,s_target_pass));if(sets==1){assert(c->sta.bssid_set&&c->sta.channel==13);assert(!memcmp(c->sta.bssid,s_target_bssid,6));}else assert(!c->sta.bssid_set&&c->sta.channel==0);return 0;}
static esp_err_t esp_wifi_connect(void){assert(s_join.phase==OGUZ_JOIN_WAIT);attempt++;return 0;}
static esp_err_t esp_netif_dhcpc_get_status(int n,int *st){(void)n;*st=0;return 0;}
static esp_err_t esp_netif_dhcpc_start(int n){(void)n;dhcp_starts++;return 0;}
static unsigned xEventGroupWaitBits(int g,unsigned mask,int clear,int all,int ticks){
 (void)g;(void)clear;(void)all;(void)ticks;
 if(mask&WIFI_FENCE_BIT)return bits&mask;
 if(mask==WIFI_DISCONNECT_ACK_BIT)return bits&mask;
 assert(attempt>=1&&attempt<=2);int action=outcome[attempt-1];
 if(mask&WIFI_ASSOCIATED_BIT){
  if(action==1||action==2){assert(oguz_wifi_flow_associated(&s_join));associated=true;bits|=WIFI_ASSOCIATED_BIT;}
  else if(action==3){assert(oguz_wifi_flow_disconnected(&s_join,202));bits|=WIFI_FAILED_BIT;}
 }else if(action==1){assert(oguz_wifi_flow_ip(&s_join));s_status.wifi=OGUZ_WIFI_CONNECTED;bits|=WIFI_CONNECTED_BIT;}
 return bits&mask;
}
'''
main=r'''
static void setup(int a,int b){memset(&s_status,0,sizeof(s_status));memset(&s_join,0,sizeof(s_join));bits=attempt=sets=delays=barriers=dhcp_starts=0;outcome[0]=a;outcome[1]=b;associated=false;fence_error=0;}
int main(void){
 setup(1,1);assert(wait_for_wifi(30000));assert(attempt==1&&sets==1&&barriers==1&&dhcp_starts==1);
 setup(3,1);assert(wait_for_wifi(30000));assert(attempt==2&&sets==2&&barriers==2);
 setup(2,2);assert(!wait_for_wifi(30000));assert(s_status.disconnect_reason==65534);
 setup(0,0);assert(!wait_for_wifi(30000));assert(s_status.disconnect_reason==65535);
 setup(3,3);assert(!wait_for_wifi(30000));assert(s_status.disconnect_reason==202);
 setup(1,1);fence_error=1;assert(!wait_for_wifi(30000));assert(attempt==0);
 setup(1,1);associated=true;assert(wait_for_wifi(30000));assert(attempt==1);
 puts("PASS: exact production STA join sequence, channel/BSSID/password preservation, event fence, already-associated disconnect, unpinned fallback, DHCP start/success/timeout, auth failure, association timeout; no driver stop/start calls. Mocked IDF, not RF hardware.");
}
'''
with tempfile.TemporaryDirectory() as t:
 p=Path(t);(p/'test.c').write_text(stubs+body+main)
 subprocess.run(['cc','-D_GNU_SOURCE','-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-variable','-fsanitize=address,undefined','-fno-pie','-no-pie','-I',str(r/'main/include'),str(p/'test.c'),str(r/'main/oguz_wifi_flow.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
