/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#include "plat.h"
#define APP_NAME "RESONANT SKY"
#define APP_SPLASH_RGB RGB(242, 178, 79)
#define APP_BLOCK 256u
#define APP_CANVAS_PX (240u * 40u)
#define APP_BLE_AT_BOOT 0
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_BLE, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u}
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
