// Copyright RIME Developers. Distributed under the BSD License.

#ifndef RIME_FUZZY_RULES_H_
#define RIME_FUZZY_RULES_H_

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <rime/common.h>
#include <rime/config/config_compiler.h>
#include <rime/config/config_types.h>

namespace rime::fuzzy {

// Generates ordered `fuzz/...` (or `derive/...` when `penalize_fuzzy` is false)
// spelling algebra formulas corresponding to `mask`.
std::vector<std::string> BuildFuzzyAlgebraRules(uint32_t mask,
                                                bool penalize_fuzzy);

// Finds the index in `speller/algebra` where full-pinyin fuzzy rules should be
// inserted: right after any leading `erase/...` rules and Unicode diacritic
// normalization (`xlit`/`xform` with non-ASCII pattern bytes), and strictly
// before abbreviations (`abbrev`) or double-pinyin/T9 transformations.
size_t FindAlgebraInsertPosition(const an<ConfigList>& algebra);

// Normalizes a raw dictionary syllable token (stripping Mandarin vowel
// diacritics, tone digits, and auxiliary suffixes like `;ab` or `[ab`) to its
// lowercase ASCII base syllable.
std::string NormalizeMandarinBaseSyllable(std::string_view token);

// Returns true if `base_syllable` is a standard Mandarin pinyin syllable.
bool IsStandardMandarinSyllable(std::string_view base_syllable);

// Inspects a linked `.schema` resource to determine whether it is a Mandarin
// pinyin / double-pinyin / T9-pinyin script schema eligible for fuzzy-pinyin
// algebra injection (excluding shape-code tables, English schemas such as
// `melt_eng`, and non-Mandarin phonetic dictionaries).
// On true, writes the primary script translator namespace (e.g. `"translator"`
// or `"smart"`) into `out_translator_ns` (when non-null) and its dictionary
// name into `out_dict_name` (when non-null).
bool IsMandarinPinyinSchema(const an<ConfigResource>& resource,
                            std::string* out_dict_name,
                            std::string* out_translator_ns = nullptr);

}  // namespace rime::fuzzy

#endif  // RIME_FUZZY_RULES_H_
