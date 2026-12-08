#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Independent C implementation of the STA scan/select/channel/BSSID/join flow
 * observed in Bruce. No Arduino/global UI dependencies or copied Bruce code. */
typedef enum { OGUZ_JOIN_OFF, OGUZ_JOIN_RESET, OGUZ_JOIN_START, OGUZ_JOIN_WAIT, OGUZ_JOIN_DHCP, OGUZ_JOIN_UP, OGUZ_JOIN_FAILED } oguz_join_phase_t;
typedef struct { oguz_join_phase_t phase; uint16_t reason; unsigned attempt; } oguz_wifi_flow_t;
void oguz_wifi_flow_reset(oguz_wifi_flow_t *f,unsigned attempt);
bool oguz_wifi_flow_disconnected(oguz_wifi_flow_t *f,uint16_t reason);
bool oguz_wifi_flow_ip(oguz_wifi_flow_t *f);
const char *oguz_wifi_reason(uint16_t reason);

bool oguz_wifi_flow_associated(oguz_wifi_flow_t *f);
