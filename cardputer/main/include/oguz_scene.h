#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "oguz_arcade.h"
#include "oguz_games_v3.h"
#include "oguz_snake.h"
/* Stateless, clipped rectangle renderer: no framebuffer or heap allocation. */
typedef void (*oguz_scene_rect_fn)(void *ctx,int x,int y,int w,int h,uint32_t rgb);
void oguz_scene_arcade(const oguz_arcade_t *game,bool overlays,oguz_scene_rect_fn rect,void *ctx);
void oguz_scene_snake(const oguz_snake_t *game,bool overlays,oguz_scene_rect_fn rect,void *ctx);
void oguz_scene_v3_games(const oguz_games_v3_t *games,oguz_v3_game_id_t id,oguz_scene_rect_fn rect,void *ctx);
void oguz_scene_boot(oguz_scene_rect_fn rect,void *ctx);
uint32_t oguz_boot_pixel(int x,int y);
