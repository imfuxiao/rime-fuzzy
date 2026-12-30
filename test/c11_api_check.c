/* Copyright RIME Developers. Distributed under the BSD License. */

#include "fuzzy_deploy_api.h"

int main(void) {
  RimeFuzzyDeployApi api;
  RIME_STRUCT_INIT(RimeFuzzyDeployApi, api);
  const uint32_t sample_mask =
      (uint32_t)kRimeFuzzy_ZH_to_Z | (uint32_t)kRimeFuzzy_ANG_to_AN;
  return (api.data_size > 0 && (sample_mask & kRimeFuzzy_AllValidMask) != 0)
             ? 0
             : 1;
}
