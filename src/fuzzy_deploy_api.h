/* Copyright RIME Developers. Distributed under the BSD License. */

#ifndef RIME_FUZZY_DEPLOY_API_H_
#define RIME_FUZZY_DEPLOY_API_H_

#include <rime_api.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum RimeFuzzyPinyinBit {
  kRimeFuzzy_ZH_to_Z = 1u << 0,
  kRimeFuzzy_Z_to_ZH = 1u << 1,
  kRimeFuzzy_CH_to_C = 1u << 2,
  kRimeFuzzy_C_to_CH = 1u << 3,
  kRimeFuzzy_SH_to_S = 1u << 4,
  kRimeFuzzy_S_to_SH = 1u << 5,
  kRimeFuzzy_N_to_L = 1u << 6,
  kRimeFuzzy_L_to_N = 1u << 7,
  kRimeFuzzy_F_to_H = 1u << 8,
  kRimeFuzzy_H_to_F = 1u << 9,
  kRimeFuzzy_R_to_L = 1u << 10,
  kRimeFuzzy_L_to_R = 1u << 11,
  kRimeFuzzy_AN_to_ANG = 1u << 12,
  kRimeFuzzy_ANG_to_AN = 1u << 13,
  kRimeFuzzy_EN_to_ENG = 1u << 14,
  kRimeFuzzy_ENG_to_EN = 1u << 15,
  kRimeFuzzy_IN_to_ING = 1u << 16,
  kRimeFuzzy_ING_to_IN = 1u << 17,
  kRimeFuzzy_IAN_to_IANG = 1u << 18,
  kRimeFuzzy_IANG_to_IAN = 1u << 19,
  kRimeFuzzy_UAN_to_UANG = 1u << 20,
  kRimeFuzzy_UANG_to_UAN = 1u << 21,
  kRimeFuzzy_AllValidMask = (1u << 22) - 1u,
};

/*
 * Configures the fuzzy-pinyin bitmask to inject into compiled Mandarin pinyin
 * and double-pinyin schemas (`build/<schema>.schema.yaml` -> `.prism.bin`)
 * during subsequent Rime deployment tasks (`deploy`, `deploy_schema`,
 * `start_maintenance(True)`).
 *
 * User source YAML files (`*.schema.yaml`, `*.custom.yaml`) are never modified,
 * and no runtime state or session management is required during input.
 *
 * When `penalize_fuzzy` is True (recommended), injected rules use `fuzz/...`
 * so exact spellings rank ahead of fuzzy spellings. When False, rules use
 * `derive/...` with equal spelling weight.
 */
RIME_DLL void rime_set_fuzzy_pinyin_mask(uint32_t mask, Bool penalize_fuzzy);

RIME_DLL uint32_t rime_get_fuzzy_pinyin_mask(Bool* out_penalize_fuzzy);

/*
 * Resets the in-process fuzzy override back to the unconfigured pass-through
 * state so incidental maintenance tasks preserve whatever `fuzzy_sig` was
 * previously deployed on disk instead of overwriting it with mask = 0.
 */
RIME_DLL void rime_clear_fuzzy_pinyin_override(void);

typedef struct rime_fuzzy_deploy_api_t {
  int data_size;
  void (*set_fuzzy_pinyin_mask)(uint32_t mask, Bool penalize_fuzzy);
  uint32_t (*get_fuzzy_pinyin_mask)(Bool* out_penalize_fuzzy);
  void (*clear_fuzzy_pinyin_override)(void);
} RimeFuzzyDeployApi;

#ifdef __cplusplus
} /* extern "C" */

namespace hamster {

enum FuzzyPinyinBit : uint32_t {
  kFuzzy_ZH_to_Z = kRimeFuzzy_ZH_to_Z,
  kFuzzy_Z_to_ZH = kRimeFuzzy_Z_to_ZH,
  kFuzzy_CH_to_C = kRimeFuzzy_CH_to_C,
  kFuzzy_C_to_CH = kRimeFuzzy_C_to_CH,
  kFuzzy_SH_to_S = kRimeFuzzy_SH_to_S,
  kFuzzy_S_to_SH = kRimeFuzzy_S_to_SH,
  kFuzzy_N_to_L = kRimeFuzzy_N_to_L,
  kFuzzy_L_to_N = kRimeFuzzy_L_to_N,
  kFuzzy_F_to_H = kRimeFuzzy_F_to_H,
  kFuzzy_H_to_F = kRimeFuzzy_H_to_F,
  kFuzzy_R_to_L = kRimeFuzzy_R_to_L,
  kFuzzy_L_to_R = kRimeFuzzy_L_to_R,
  kFuzzy_AN_to_ANG = kRimeFuzzy_AN_to_ANG,
  kFuzzy_ANG_to_AN = kRimeFuzzy_ANG_to_AN,
  kFuzzy_EN_to_ENG = kRimeFuzzy_EN_to_ENG,
  kFuzzy_ENG_to_EN = kRimeFuzzy_ENG_to_EN,
  kFuzzy_IN_to_ING = kRimeFuzzy_IN_to_ING,
  kFuzzy_ING_to_IN = kRimeFuzzy_ING_to_IN,
  kFuzzy_IAN_to_IANG = kRimeFuzzy_IAN_to_IANG,
  kFuzzy_IANG_to_IAN = kRimeFuzzy_IANG_to_IAN,
  kFuzzy_UAN_to_UANG = kRimeFuzzy_UAN_to_UANG,
  kFuzzy_UANG_to_UAN = kRimeFuzzy_UANG_to_UAN,
};

RIME_DLL void set_fuzzy_pinyin_mask(uint32_t mask, bool penalize_fuzzy = true);

RIME_DLL uint32_t get_fuzzy_pinyin_mask(bool* out_penalize_fuzzy = nullptr);

RIME_DLL void clear_fuzzy_pinyin_override();

} /* namespace hamster */
#endif /* __cplusplus */

#endif /* RIME_FUZZY_DEPLOY_API_H_ */
