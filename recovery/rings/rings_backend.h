/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void sky_rings_init(void);
void sky_rings_note(int note);
void sky_rings_sample(float *left, float *right);
#ifdef __cplusplus
}
#endif
