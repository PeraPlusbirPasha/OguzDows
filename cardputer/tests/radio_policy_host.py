"""Compile exact production admission/SNTP functions against deterministic mocks."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1];s=(root/'main/oguz_net.c').read_text()
def fn(name):
 import re
 m=re.search(r'^(?:static )?(?:esp_err_t|bool) '+name+r'\([^;]*?\) \{',s,re.M);assert m,name
 start=m.start();p=s.index('{',start);depth=1;i=p+1
 while depth:
  if s[i]=='{':depth+=1
  elif s[i]=='}':depth-=1
  i+=1
 return s[start:i]
# Wi-Fi/IP callback must not dispatch radio, RSS or NTP work.
a=s.index('static void on_wifi_event(');b=s.index('\nstatic ',a+8);cb=s[a:b]
for bad in ['REQ_RADIO','REQ_NEWS','REQ_NTP','sync_network_clock(','oguz_net_play_radio(','oguz_net_fetch_news(']:assert bad not in cb,bad
head=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#define ESP_OK 0
#define ESP_FAIL 1
#define ESP_ERR_INVALID_STATE 2
#define OGUZ_NET_JOB_NONE 0
#define REQ_SCAN 1
#define pdMS_TO_TICKS(x) (x)
#define taskENTER_CRITICAL(x) ((void)0)
#define taskEXIT_CRITICAL(x) ((void)0)
#define ESP_NETIF_SNTP_DEFAULT_CONFIG(x) ((esp_sntp_config_t){0})
typedef int esp_err_t;
typedef struct{int type;}net_request_t;
typedef struct{bool start,wait_for_sync,server_from_dhcp;void*sync_cb;int num_of_servers;const char*servers[2];}esp_sntp_config_t;
static bool s_connect_pending,s_scanning,s_scan_pending,s_job_reserved,s_sntp_started,s_sntp_pending;
static struct {int job;bool clock_synced;}s_status;
static int queued,enqueue_error,inits,starts,waits,deinits,clock_result;
static time_t fake_time;
#define time fake_clock
static time_t fake_clock(time_t*out){if(out)*out=fake_time;return fake_time;}
static int enqueue(const net_request_t*r){(void)r;queued++;return enqueue_error;}
static int esp_netif_sntp_init(const esp_sntp_config_t*c){assert(!c->start&&!c->wait_for_sync&&!c->server_from_dhcp);inits++;return ESP_OK;}
static int esp_netif_sntp_start(void){starts++;return ESP_OK;}
static int esp_netif_sntp_sync_wait(int ms){assert(ms==4000);waits++;if(!clock_result)fake_time=1800000000;return clock_result;}
static void esp_netif_sntp_deinit(void){deinits++;}
static const char *TAG="policy";
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
static const char *esp_err_to_name(int e){(void)e;return "err";}
static bool set_build_time(void){return false;}
static bool sync_clock_via_http_date(void){return false;} /* rc90 onarim: rc56 HTTP-date adimi mock'lanmisti */
'''
main=r'''
int main(void){net_request_t r={0};
assert(oguz_net_wifi_scan()==ESP_OK&&s_scan_pending&&queued==1);
assert(enqueue_exclusive(&r)==ESP_ERR_INVALID_STATE&&queued==1);
assert(oguz_net_wifi_scan()==ESP_ERR_INVALID_STATE&&queued==1);
s_scan_pending=false;s_scanning=true;assert(enqueue_exclusive(&r)==ESP_ERR_INVALID_STATE);
s_scanning=false;assert(enqueue_exclusive(&r)==ESP_OK&&s_job_reserved&&queued==2);
assert(enqueue_exclusive(&r)==ESP_ERR_INVALID_STATE&&queued==2);
assert(oguz_net_wifi_scan()==ESP_ERR_INVALID_STATE&&queued==2);
s_job_reserved=false;enqueue_error=ESP_FAIL;assert(enqueue_exclusive(&r)==ESP_FAIL&&!s_job_reserved);
assert(oguz_net_wifi_scan()==ESP_FAIL&&!s_scan_pending);
enqueue_error=0;s_connect_pending=true;assert(enqueue_exclusive(&r)==ESP_ERR_INVALID_STATE);assert(oguz_net_wifi_scan()==ESP_ERR_INVALID_STATE);
assert(sync_network_clock_impl(false));assert(inits==1&&starts==1&&waits==1&&deinits==1&&!s_sntp_started&&!s_sntp_pending&&s_status.clock_synced);
assert(sync_network_clock_impl(false));assert(inits==1&&deinits==1);
fake_time=0;clock_result=ESP_FAIL;assert(!sync_network_clock_impl(false));assert(deinits==5&&waits==5&&!s_sntp_started&&!s_sntp_pending);
clock_result=0;assert(sync_network_clock_impl(false));assert(deinits==6&&waits==6);
puts("PASS: exact production admission: one selected job, scans/RSS/radio/NTP mutually gated, queue failure releases reservation; SNTP on demand, valid clock reused, success/timeout both deinitialize; Wi-Fi callback starts no radio/RSS/NTP");}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp)/'policy.c';p.write_text(head+fn('enqueue_exclusive')+fn('oguz_net_wifi_scan')+fn('sync_network_clock_impl')+main)
 subprocess.run(['cc','-std=gnu11','-g','-fsanitize=address,undefined','-no-pie',str(p),'-o',tmp+'/test'],check=True)
 subprocess.run([tmp+'/test'],check=True)
