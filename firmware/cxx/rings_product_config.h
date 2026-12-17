/* SPDX-License-Identifier: GPL-3.0-only
 * Product Rings selector validation shared by the C ABI and host tests. */
#ifndef RIC_RINGS_PRODUCT_CONFIG_H
#define RIC_RINGS_PRODUCT_CONFIG_H

#include <stdint.h>

#define RIC_RINGS_PRODUCT_MODEL_COUNT 5u

static inline int ric_rings_product_model_supported(uint32_t model)
{
    return model < RIC_RINGS_PRODUCT_MODEL_COUNT;
}

static inline int ric_rings_product_polyphony_supported(uint32_t polyphony)
{
    return polyphony == 1u || polyphony == 2u || polyphony == 4u;
}

#endif
