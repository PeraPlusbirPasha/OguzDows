#include "oguz_wifi_flow.h"
void oguz_wifi_flow_reset(oguz_wifi_flow_t *f,unsigned attempt) { f->phase=OGUZ_JOIN_RESET;f->reason=0;f->attempt=attempt; }
bool oguz_wifi_flow_disconnected(oguz_wifi_flow_t *f,uint16_t reason) {
    if(f->phase==OGUZ_JOIN_WAIT || f->phase==OGUZ_JOIN_DHCP || f->phase==OGUZ_JOIN_UP){f->phase=OGUZ_JOIN_FAILED;f->reason=reason;return true;}
    return false; /* delayed intentional disconnect must not fail the next join */
}
bool oguz_wifi_flow_ip(oguz_wifi_flow_t *f) {
    if(f->phase!=OGUZ_JOIN_WAIT && f->phase!=OGUZ_JOIN_DHCP)return false;
    f->phase=OGUZ_JOIN_UP;f->reason=0;return true;
}
const char *oguz_wifi_reason(uint16_t r) {
    switch(r){
    case 2:case 15:case 202:case 204:return "Parola veya WPA doğrulaması başarısız";
    case 201:case 210:case 211:case 212:return "Ağ bulunamadı; 2.4 GHz ağını kontrol edin";
    case 203:return "Modem bağlantıyı reddetti";
    case 200:return "Sinyal kayboldu; modeme yaklaşın";
    case 65534:return "Modeme bağlı; DHCP IP vermedi";
    case 65535:return "DHCP/bağlantı zaman aşımı";
    default:return "Bağlantı kesildi; tekrar denenebilir";
    }
}

bool oguz_wifi_flow_associated(oguz_wifi_flow_t *f){if(f->phase!=OGUZ_JOIN_WAIT)return false;f->phase=OGUZ_JOIN_DHCP;return true;}
