#pragma once

#include <stdbool.h>
#include <stdint.h>

/* rc83: AD-Arcade oyunlari (oguz_arcade.cpp) icin C arayuzu.
 * v3 id araligi [OGUZ_V3_GAME_ARCADE_FIRST .. OGUZ_V3_GAME_SNAKE]. */
#ifdef __cplusplus
extern "C" {
#endif
bool oguz_arcade_is_id(int v3_id);
bool oguz_arcade_begin(int v3_id);   /* FB ayirir + oyun begin() cagirir */
bool oguz_arcade_tick(void);         /* false donerse oyun bitti (g_quit) */
void oguz_arcade_stop(void);         /* FB + indeks tamponunu birakir */
uint16_t *oguz_arcade_fb(void);      /* 240x135 RGB565 lv_canvas tamponu */
#ifdef __cplusplus
}
#endif
