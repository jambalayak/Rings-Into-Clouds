/* SPDX-License-Identifier: GPL-3.0-only
 * Compile-only API check for the FM-1 upstream Marbles wrapper.
 */
#include "marbles_upstream_adapter.h"

static_assert(ric::kMarblesUpstreamMaxBlockSamples == 256,
              "Marbles block capacity changed unexpectedly");

void ric_marbles_upstream_adapter_compile_smoke(
    ric::MarblesUpstreamAdapter* adapter) {
  if (adapter) {
    (void)adapter->initialized();
  }
}
