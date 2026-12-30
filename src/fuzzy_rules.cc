// Copyright RIME Developers. Distributed under the BSD License.

#include "fuzzy_rules.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include <rime/config/config_component.h>
#include <rime/dict/table.h>
#include <rime/resource.h>
#include <rime/service.h>

#include "fuzzy_deploy_api.h"

namespace rime::fuzzy {
namespace {

// Sorted table of all canonical Mandarin pinyin base syllables (including
// common `v` / `ue` / `ve` orthographic variants used across Rime dictionaries
// such as luna_pinyin, rime_ice, terra_pinyin, moran, and wanxiang).
constexpr std::string_view kMandarinSyllables[] = {
    "a",     "ai",    "an",     "ang",   "ao",    "ba",    "bai",    "ban",
    "bang",  "bao",   "bei",    "ben",   "beng",  "bi",    "bian",   "biang",
    "biao",  "bie",   "bin",    "bing",  "bo",    "bu",    "ca",     "cai",
    "can",   "cang",  "cao",    "ce",    "cei",   "cen",   "ceng",   "cha",
    "chai",  "chan",  "chang",  "chao",  "che",   "chen",  "cheng",  "chi",
    "chong", "chou",  "chu",    "chua",  "chuai", "chuan", "chuang", "chui",
    "chun",  "chuo",  "ci",     "cong",  "cou",   "cu",    "cuan",   "cui",
    "cun",   "cuo",   "da",     "dai",   "dan",   "dang",  "dao",    "de",
    "dei",   "den",   "deng",   "di",    "dia",   "dian",  "diao",   "die",
    "ding",  "diu",   "dong",   "dou",   "du",    "duan",  "dui",    "dun",
    "duo",   "e",     "ei",     "en",    "eng",   "er",    "fa",     "fan",
    "fang",  "fei",   "fen",    "feng",  "fiao",  "fo",    "fou",    "fu",
    "ga",    "gai",   "gan",    "gang",  "gao",   "ge",    "gei",    "gen",
    "geng",  "gong",  "gou",    "gu",    "gua",   "guai",  "guan",   "guang",
    "gui",   "gun",   "guo",    "ha",    "hai",   "han",   "hang",   "hao",
    "he",    "hei",   "hen",    "heng",  "hong",  "hou",   "hu",     "hua",
    "huai",  "huan",  "huang",  "hui",   "hun",   "huo",   "ji",     "jia",
    "jian",  "jiang", "jiao",   "jie",   "jin",   "jing",  "jiong",  "jiu",
    "ju",    "juan",  "jue",    "jun",   "jv",    "jvan",  "jve",    "jvn",
    "ka",    "kai",   "kan",    "kang",  "kao",   "ke",    "kei",    "ken",
    "keng",  "kong",  "kou",    "ku",    "kua",   "kuai",  "kuan",   "kuang",
    "kui",   "kun",   "kuo",    "la",    "lai",   "lan",   "lang",   "lao",
    "le",    "lei",   "leng",   "li",    "lia",   "lian",  "liang",  "liao",
    "lie",   "lin",   "ling",   "liu",   "lo",    "long",  "lou",    "lu",
    "luan",  "lue",   "lun",    "luo",   "lv",    "lve",   "ma",     "mai",
    "man",   "mang",  "mao",    "me",    "mei",   "men",   "meng",   "mi",
    "mian",  "miao",  "mie",    "min",   "ming",  "miu",   "mo",     "mou",
    "mu",    "na",    "nai",    "nan",   "nang",  "nao",   "ne",     "nei",
    "nen",   "neng",  "ni",     "nia",   "nian",  "niang", "niao",   "nie",
    "nin",   "ning",  "niu",    "nong",  "nou",   "nu",    "nuan",   "nue",
    "nun",   "nuo",   "nv",     "nve",   "o",     "ou",    "pa",     "pai",
    "pan",   "pang",  "pao",    "pei",   "pen",   "peng",  "pi",     "pian",
    "piao",  "pie",   "pin",    "ping",  "po",    "pou",   "pu",     "qi",
    "qia",   "qian",  "qiang",  "qiao",  "qie",   "qin",   "qing",   "qiong",
    "qiu",   "qu",    "quan",   "que",   "qun",   "qv",    "qvan",   "qve",
    "qvn",   "ran",   "rang",   "rao",   "re",    "ren",   "reng",   "ri",
    "rong",  "rou",   "ru",     "rua",   "ruan",  "rui",   "run",    "ruo",
    "sa",    "sai",   "san",    "sang",  "sao",   "se",    "sen",    "seng",
    "sha",   "shai",  "shan",   "shang", "shao",  "she",   "shei",   "shen",
    "sheng", "shi",   "shou",   "shu",   "shua",  "shuai", "shuan",  "shuang",
    "shui",  "shun",  "shuo",   "si",    "song",  "sou",   "su",     "suan",
    "sui",   "sun",   "suo",    "ta",    "tai",   "tan",   "tang",   "tao",
    "te",    "tei",   "teng",   "ti",    "tian",  "tiao",  "tie",    "ting",
    "tong",  "tou",   "tu",     "tuan",  "tui",   "tun",   "tuo",    "wa",
    "wai",   "wan",   "wang",   "wei",   "wen",   "weng",  "wo",     "wu",
    "xi",    "xia",   "xian",   "xiang", "xiao",  "xie",   "xin",    "xing",
    "xiong", "xiu",   "xu",     "xuan",  "xue",   "xun",   "xv",     "xvan",
    "xve",   "xvn",   "ya",     "yan",   "yang",  "yao",   "ye",     "yi",
    "yin",   "ying",  "yo",     "yong",  "you",   "yu",    "yuan",   "yue",
    "yun",   "za",    "zai",    "zan",   "zang",  "zao",   "ze",     "zei",
    "zen",   "zeng",  "zha",    "zhai",  "zhan",  "zhang", "zhao",   "zhe",
    "zhei",  "zhen",  "zheng",  "zhi",   "zhong", "zhou",  "zhu",    "zhua",
    "zhuai", "zhuan", "zhuang", "zhui",  "zhun",  "zhuo",  "zi",     "zong",
    "zou",   "zu",    "zuan",   "zui",   "zun",   "zuo",
};

bool HasNonAsciiByte(std::string_view text) {
  for (unsigned char c : text) {
    if (c >= 0x80u) {
      return true;
    }
  }
  return false;
}

// Returns true if `text` contains UTF-8 Mandarin toned/diacritic Latin letters
// (U+00C0..U+027F such as āáǎàōóǒòēéěèīíǐìūúǔùǖǘǚǜüńňǹê, Combining Diacritical
// Marks U+0300..U+036F such as m̄/m̀/n̄, or Latin Extended Additional
// U+1E00..U+1EFF such as ḿ/ế/ề), while excluding double-pinyin placeholders
// like circled letters (Ⓠ..Ⓩ, ①..④) or Roman numerals (Ⅰ..Ⅻ).
bool HasMandarinDiacritic(std::string_view text) {
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char b0 = static_cast<unsigned char>(text[i]);
    if (b0 < 0x80u) {
      continue;
    }
    if (i + 1 < text.size()) {
      const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
      if ((b1 & 0xC0u) == 0x80u) {
        if ((b0 >= 0xC3u && b0 <= 0xC9u) || b0 == 0xCCu || b0 == 0xCDu) {
          return true;
        }
      }
    }
    if (i + 2 < text.size()) {
      const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
      const unsigned char b2 = static_cast<unsigned char>(text[i + 2]);
      if (b0 == 0xE1u && b1 >= 0xB8u && b1 <= 0xBFu && (b2 & 0xC0u) == 0x80u) {
        return true;
      }
    }
  }
  return false;
}

// Returns true if `text` contains double-pinyin target placeholders such as
// ASCII uppercase letters (`A`..`Z`) or enclosed circled letters (`Ⓐ`..`ⓩ`).
bool HasDoublePinyinPlaceholder(std::string_view text) {
  for (size_t i = 0; i < text.size(); ++i) {
    const unsigned char b0 = static_cast<unsigned char>(text[i]);
    if (b0 >= 'A' && b0 <= 'Z') {
      return true;
    }
    // U+24B6..U+24E9 (Ⓐ..ⓩ): UTF-8 E2 92 B6..BF or E2 93 80..A9
    if (b0 == 0xE2u && i + 2 < text.size()) {
      const unsigned char b1 = static_cast<unsigned char>(text[i + 1]);
      const unsigned char b2 = static_cast<unsigned char>(text[i + 2]);
      if ((b1 == 0x92u && b2 >= 0xB6u && b2 <= 0xBFu) ||
          (b1 == 0x93u && b2 >= 0x80u && b2 <= 0xA9u)) {
        return true;
      }
    }
  }
  return false;
}

struct ParsedAlgebraFormula {
  std::string_view op;
  std::string_view lhs;
  std::string_view rhs;
  bool valid = false;
};

ParsedAlgebraFormula ParseAlgebraFormula(std::string_view def) {
  ParsedAlgebraFormula out;
  const size_t sep_pos = def.find_first_not_of("zyxwvutsrqponmlkjihgfedcba");
  if (sep_pos == std::string_view::npos || sep_pos == 0) {
    return out;
  }
  out.op = def.substr(0, sep_pos);
  const char sep = def[sep_pos];
  const size_t second_sep = def.find(sep, sep_pos + 1);
  if (out.op == "erase") {
    out.lhs = second_sep == std::string_view::npos
                  ? def.substr(sep_pos + 1)
                  : def.substr(sep_pos + 1, second_sep - sep_pos - 1);
    out.valid = !out.lhs.empty();
    return out;
  }
  if (second_sep == std::string_view::npos) {
    return out;
  }
  out.lhs = def.substr(sep_pos + 1, second_sep - sep_pos - 1);
  const size_t third_sep = def.find(sep, second_sep + 1);
  out.rhs = third_sep == std::string_view::npos
                ? def.substr(second_sep + 1)
                : def.substr(second_sep + 1, third_sep - second_sep - 1);
  out.valid = !out.lhs.empty();
  return out;
}

bool IsIgnoredInterjectionToken(std::string_view s) {
  return s == "xx" || s == "hm" || s == "hng" || s == "m" || s == "n" ||
         s == "ng";
}

// Maps precomposed UTF-8 Mandarin toned letters (āáǎà, ōóǒò, ēéěè, īíǐì, ūúǔù,
// ǖǘǚǜ, ü, ńňǹ) to their ASCII pinyin letter (`a`, `o`, `e`, `i`, `u`, `v`,
// `n`). Returns '\0' if the 2-byte sequence is not a Mandarin precomposed char.
char DecodeUtf8MandarinVowel2(unsigned char b0, unsigned char b1) {
  if (b0 == 0xC3u) {
    switch (b1) {
      case 0xA0u:  // à
      case 0xA1u:  // á
        return 'a';
      case 0xA8u:  // è
      case 0xA9u:  // é
      case 0xAAu:  // ê
        return 'e';
      case 0xACu:  // ì
      case 0xADu:  // í
        return 'i';
      case 0xB2u:  // ò
      case 0xB3u:  // ó
        return 'o';
      case 0xB9u:  // ù
      case 0xBAu:  // ú
        return 'u';
      case 0xBCu:  // ü
        return 'v';
      default:
        return '\0';
    }
  }
  if (b0 == 0xC4u) {
    switch (b1) {
      case 0x81u:  // ā
        return 'a';
      case 0x93u:  // ē
        return 'e';
      case 0xABu:  // ī
        return 'i';
      default:
        return '\0';
    }
  }
  if (b0 == 0xC5u) {
    switch (b1) {
      case 0x84u:  // ń
      case 0x88u:  // ň
        return 'n';
      case 0x8Du:  // ō
        return 'o';
      case 0xABu:  // ū
        return 'u';
      default:
        return '\0';
    }
  }
  if (b0 == 0xC7u) {
    switch (b1) {
      case 0x8Eu:  // ǎ
        return 'a';
      case 0x90u:  // ǐ
        return 'i';
      case 0x92u:  // ǒ
        return 'o';
      case 0x94u:  // ǔ
        return 'u';
      case 0x96u:  // ǖ
      case 0x98u:  // ǘ
      case 0x9Au:  // ǚ
      case 0x9Cu:  // ǜ
        return 'v';
      case 0xB9u:  // ǹ
        return 'n';
      default:
        return '\0';
    }
  }
  return '\0';
}

bool IsReservedTopLevelSchemaKey(const std::string& key) {
  static const std::set<std::string_view> kReserved = {
      "__build_info", "ascii_composer", "editor",  "engine",    "grammar",
      "key_binder",   "layout",         "menu",    "navigator", "punctuator",
      "recognizer",   "reverse_lookup", "schema",  "selector",  "speller",
      "style",        "switcher",       "switches"};
  return key.empty() || kReserved.count(key) > 0 ||
         key.rfind("reverse_", 0) == 0;
}

bool HasImplicitTableTranslatorTraits(ConfigMap* root, const std::string& ns) {
  auto section = As<ConfigMap>(root->Get(ns));
  if (!section) {
    return false;
  }
  if (auto db_class = section->GetValue("db_class")) {
    if (db_class->str() == "tabledb" || db_class->str() == "stabledb") {
      return true;
    }
  }
  if (section->HasKey("enable_encoder") ||
      section->HasKey("encode_commit_history") ||
      section->HasKey("max_phrase_length")) {
    return true;
  }
  if (section->HasKey("spelling_hints") || section->HasKey("max_homophones") ||
      section->HasKey("core_word_length") ||
      section->HasKey("max_word_length")) {
    return false;
  }
  if (auto enable_sentence = section->GetValue("enable_sentence")) {
    bool val = true;
    if (enable_sentence->GetBool(&val) && !val) {
      return true;
    }
  }
  return false;
}

bool IsPrimaryAbcTranslatorSection(ConfigMap* root,
                                   const std::string& ns,
                                   std::string* out_dict) {
  auto section = As<ConfigMap>(root->Get(ns));
  if (!section || section->HasKey("target")) {
    return false;
  }
  auto dict_val = section->GetValue("dictionary");
  if (!dict_val || dict_val->str().empty()) {
    return false;
  }
  if (auto prefix_val = section->GetValue("prefix")) {
    if (!prefix_val->str().empty()) {
      auto tag_val = section->GetValue("tag");
      if (!tag_val || tag_val->str() != "abc") {
        return false;
      }
    }
  }
  if (auto tag_val = section->GetValue("tag")) {
    if (!tag_val->str().empty() && tag_val->str() != "abc") {
      return false;
    }
  }
  *out_dict = dict_val->str();
  return true;
}

bool ResolvePrimaryScriptTranslator(ConfigMap* root,
                                    std::string* out_ns,
                                    std::string* out_dict) {
  auto engine = As<ConfigMap>(root->Get("engine"));
  if (!engine) {
    return false;
  }
  auto translators = As<ConfigList>(engine->Get("translators"));
  if (!translators) {
    return false;
  }

  static const std::set<std::string_view> kScriptFactories = {
      "script_translator",
      "r10n_translator",
      "pinyin_correction_translator",
      "double_pinyin_correction_translator",
  };
  static const std::set<std::string_view> kTableFactories = {
      "table_translator",
      "pinyin_correction_table_translator",
      "double_pinyin_correction_table_translator",
  };

  bool has_default_script = false;
  std::string default_script_dict;
  std::string custom_script_ns;
  std::string custom_script_dict;
  bool has_lua_translator = false;
  std::set<std::string> excluded_namespaces;

  for (size_t i = 0; i < translators->size(); ++i) {
    an<ConfigValue> spec_val = translators->GetValueAt(i);
    if (!spec_val) {
      if (auto spec_map = As<ConfigMap>(translators->GetAt(i))) {
        spec_val = spec_map->GetValue("name");
      }
    }
    if (!spec_val) {
      continue;
    }
    const std::string& prescription = spec_val->str();
    const size_t at = prescription.find('@');
    const std::string_view factory =
        at == std::string::npos ? std::string_view(prescription)
                                : std::string_view(prescription).substr(0, at);
    const std::string ns =
        at == std::string::npos ? "translator" : prescription.substr(at + 1);

    if (factory == "reverse_lookup_translator") {
      excluded_namespaces.insert(ns);
      continue;
    }
    if (factory == "lua_translator") {
      has_lua_translator = true;
      continue;
    }
    if (kTableFactories.count(factory) > 0) {
      if (ns == "translator") {
        return false;
      }
      excluded_namespaces.insert(ns);
      continue;
    }
    if (kScriptFactories.count(factory) > 0) {
      std::string dict_name;
      if (!IsPrimaryAbcTranslatorSection(root, ns, &dict_name)) {
        continue;
      }
      if (ns == "translator") {
        has_default_script = true;
        default_script_dict = std::move(dict_name);
      } else if (custom_script_ns.empty()) {
        custom_script_ns = ns;
        custom_script_dict = std::move(dict_name);
      }
    }
  }

  if (has_default_script) {
    *out_ns = "translator";
    *out_dict = std::move(default_script_dict);
    return true;
  }
  if (!custom_script_ns.empty()) {
    *out_ns = std::move(custom_script_ns);
    *out_dict = std::move(custom_script_dict);
    return true;
  }
  if (has_lua_translator) {
    std::string dict_name;
    if (excluded_namespaces.count("translator") == 0 &&
        !HasImplicitTableTranslatorTraits(root, "translator") &&
        IsPrimaryAbcTranslatorSection(root, "translator", &dict_name)) {
      *out_ns = "translator";
      *out_dict = std::move(dict_name);
      return true;
    }
    // Support Lua-instantiated primary script sections such as moran's `smart`.
    for (auto it = root->begin(); it != root->end(); ++it) {
      const std::string& key = it->first;
      if (key == "translator" || IsReservedTopLevelSchemaKey(key) ||
          excluded_namespaces.count(key) > 0 ||
          HasImplicitTableTranslatorTraits(root, key)) {
        continue;
      }
      if (IsPrimaryAbcTranslatorSection(root, key, &dict_name)) {
        *out_ns = key;
        *out_dict = std::move(dict_name);
        return true;
      }
    }
  }
  return false;
}

struct SyllabaryProbeStats {
  size_t total_tokens = 0;
  size_t valid_mandarin_tokens = 0;
  size_t multi_letter_mandarin_tokens = 0;
  bool has_cjk_or_non_ascii_text = false;

  void ObserveCode(std::string_view code) {
    size_t pos = 0;
    while (pos < code.size()) {
      while (pos < code.size() && (code[pos] == ' ' || code[pos] == '\'')) {
        ++pos;
      }
      if (pos >= code.size()) {
        break;
      }
      size_t end = pos;
      while (end < code.size() && code[end] != ' ' && code[end] != '\'') {
        ++end;
      }
      const std::string base =
          NormalizeMandarinBaseSyllable(code.substr(pos, end - pos));
      pos = end;
      if (base.empty() || IsIgnoredInterjectionToken(base)) {
        continue;
      }
      ++total_tokens;
      if (IsStandardMandarinSyllable(base)) {
        ++valid_mandarin_tokens;
        if (base.size() >= 2) {
          ++multi_letter_mandarin_tokens;
        }
      }
    }
  }

  bool IsMandarin() const {
    if (total_tokens == 0 || multi_letter_mandarin_tokens == 0 ||
        !has_cjk_or_non_ascii_text) {
      return false;
    }
    // Require >= 75% of sampled syllable tokens to be standard Mandarin pinyin.
    return valid_mandarin_tokens * 4 >= total_tokens * 3;
  }
};

bool ProbeCompiledTable(const path& table_path, bool* out_is_mandarin) {
  std::error_code ec;
  if (table_path.empty() || !std::filesystem::is_regular_file(table_path, ec)) {
    return false;
  }
  Table table(table_path);
  if (!table.Load() || !table.metadata()) {
    return false;
  }
  const uint32_t num_syllables = table.metadata()->num_syllables;
  if (num_syllables == 0) {
    return false;
  }

  SyllabaryProbeStats stats;
  const uint32_t kMaxSamples = 64;
  const uint32_t stride =
      num_syllables > kMaxSamples ? (num_syllables / kMaxSamples) : 1u;
  uint32_t sampled = 0;
  for (uint32_t id = 0; id < num_syllables && sampled < kMaxSamples;
       id += stride, ++sampled) {
    const std::string syll = table.GetSyllableById(static_cast<int>(id));
    stats.ObserveCode(syll);
    if (!stats.has_cjk_or_non_ascii_text) {
      TableAccessor acc = table.QueryWords(static_cast<int>(id));
      if (!acc.exhausted() && acc.entry()) {
        const std::string word = table.GetEntryText(*acc.entry());
        if (HasNonAsciiByte(word)) {
          stats.has_cjk_or_non_ascii_text = true;
        }
      }
    }
  }
  *out_is_mandarin = stats.IsMandarin();
  return true;
}

bool NeedsMoreSourceDictSamples(const SyllabaryProbeStats& stats) {
  constexpr size_t kMinTokens = 48;
  constexpr size_t kMaxSingleLetterRunScan = 4096;
  if (stats.total_tokens < kMinTokens) {
    return true;
  }
  // Alphabetically sorted single-character Mandarin tables (e.g. full Unicode
  // character tables) can begin with >48 homophones of single-letter `a`/`ā`.
  // Keep scanning until multi-letter syllables (such as `ai`) are observed, as
  // long as the tokens seen so far are valid Mandarin syllables.
  if (stats.multi_letter_mandarin_tokens == 0 &&
      stats.total_tokens < kMaxSingleLetterRunScan &&
      stats.valid_mandarin_tokens * 4 >= stats.total_tokens * 3) {
    return true;
  }
  return false;
}

void CollectSourceDictSamples(const std::string& dict_name,
                              ResourceResolver* resolver,
                              std::set<std::string>* visited,
                              SyllabaryProbeStats* stats) {
  if (!resolver || !NeedsMoreSourceDictSamples(*stats) ||
      !visited->insert(dict_name).second) {
    return;
  }

  const path dict_path = resolver->ResolvePath(dict_name + ".dict.yaml");
  std::error_code ec;
  if (dict_path.empty() || !std::filesystem::is_regular_file(dict_path, ec)) {
    return;
  }

  std::ifstream fin(dict_path.c_str());
  if (!fin.is_open()) {
    return;
  }

  std::stringstream header_stream;
  std::string line;
  bool found_doc_end = false;
  while (std::getline(fin, line)) {
    while (!line.empty() &&
           (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
      line.pop_back();
    }
    header_stream << line << '\n';
    if (line == "...") {
      found_doc_end = true;
      break;
    }
  }
  if (!found_doc_end) {
    return;
  }

  Config header;
  if (!header.LoadFromStream(header_stream)) {
    return;
  }

  int text_col = 0;
  int code_col = 1;
  if (auto columns = header.GetList("columns")) {
    text_col = -1;
    code_col = -1;
    for (size_t i = 0; i < columns->size(); ++i) {
      if (auto col = columns->GetValueAt(i)) {
        if (col->str() == "text") {
          text_col = static_cast<int>(i);
        } else if (col->str() == "code") {
          code_col = static_cast<int>(i);
        }
      }
    }
  }

  if (code_col >= 0) {
    while (NeedsMoreSourceDictSamples(*stats) && std::getline(fin, line)) {
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      if (line.empty() || line[0] == '#') {
        continue;
      }
      std::vector<std::string_view> fields;
      size_t start = 0;
      while (start <= line.size()) {
        const size_t tab = line.find('\t', start);
        if (tab == std::string::npos) {
          fields.emplace_back(line.data() + start, line.size() - start);
          break;
        }
        fields.emplace_back(line.data() + start, tab - start);
        start = tab + 1;
      }
      if (static_cast<int>(fields.size()) <= code_col) {
        continue;
      }
      if (text_col >= 0 && static_cast<int>(fields.size()) > text_col &&
          HasNonAsciiByte(fields[static_cast<size_t>(text_col)])) {
        stats->has_cjk_or_non_ascii_text = true;
      }
      stats->ObserveCode(fields[static_cast<size_t>(code_col)]);
    }
  }
  fin.close();

  if (!NeedsMoreSourceDictSamples(*stats)) {
    return;
  }
  if (auto imports = header.GetList("import_tables")) {
    for (size_t i = 0; i < imports->size(); ++i) {
      if (auto sub = imports->GetValueAt(i)) {
        CollectSourceDictSamples(sub->str(), resolver, visited, stats);
        if (!NeedsMoreSourceDictSamples(*stats)) {
          break;
        }
      }
    }
  }
}

bool IsMandarinPinyinDictionary(const std::string& dict_name) {
  {
    the<ResourceResolver> table_resolver(
        Service::instance().CreateDeployedResourceResolver(
            {"table", "", ".table.bin"}));
    bool is_mandarin = false;
    if (table_resolver &&
        ProbeCompiledTable(table_resolver->ResolvePath(dict_name),
                           &is_mandarin)) {
      return is_mandarin;
    }
  }

  the<ResourceResolver> source_resolver(
      Service::instance().CreateResourceResolver({"source_file", "", ""}));
  std::set<std::string> visited;
  SyllabaryProbeStats stats;
  CollectSourceDictSamples(dict_name, source_resolver.get(), &visited, &stats);
  return stats.IsMandarin();
}

}  // namespace

std::vector<std::string> BuildFuzzyAlgebraRules(uint32_t mask) {
  std::vector<std::string> rules;
  const uint32_t effective =
      mask & static_cast<uint32_t>(kRimeFuzzy_AllValidMask);
  if (effective == 0) {
    return rules;
  }

  bool emitted_initial = false;
  auto add_initial = [&](const char* body) {
    rules.push_back(std::string("derive") + body);
    emitted_initial = true;
  };
  bool emitted_final = false;
  auto add_final = [&](const char* body) {
    rules.push_back(std::string("derive") + body);
    emitted_final = true;
  };

  // 1. Initial consonant fuzzy rules.
  // Each derived initial temporarily carries a leading `@` sentinel which is
  // stripped once at the end of the initial stage (`xform/^@//`). This prevents
  // unwanted transitive chaining across distinct rules (e.g. `N_to_L` +
  // `L_to_R` falsely synthesizing `N_to_R`: `nan -> lan -> ran`) as well as
  // redundant bidirectional round-trips, while keeping initials and finals
  // fully composable across the two stages.
  if (effective & kRimeFuzzy_ZH_to_Z) {
    add_initial("/^zh/@z/");
  }
  if (effective & kRimeFuzzy_Z_to_ZH) {
    add_initial("/^z([^h])/@zh$1/");
  }
  if (effective & kRimeFuzzy_CH_to_C) {
    add_initial("/^ch/@c/");
  }
  if (effective & kRimeFuzzy_C_to_CH) {
    add_initial("/^c([^h])/@ch$1/");
  }
  if (effective & kRimeFuzzy_SH_to_S) {
    add_initial("/^sh/@s/");
  }
  if (effective & kRimeFuzzy_S_to_SH) {
    add_initial("/^s([^h])/@sh$1/");
  }
  if (effective & kRimeFuzzy_N_to_L) {
    add_initial("/^n/@l/");
  }
  if (effective & kRimeFuzzy_L_to_N) {
    add_initial("/^l/@n/");
  }
  // Suffix pattern matching end-of-syllable, tone digits (`0-9`), or ASCII
  // auxiliary-code delimiters (`;`, `[`, etc.) without ever matching ASCII
  // letters or trailing UTF-8 multibyte vowels (e.g. `è` in `luè`).
#define FUZZY_SUFFIX "($|[0-9;\\[\\],._-].*)"
#define FUZZY_A "(a|ā|á|ǎ|à)"
#define FUZZY_E "(e|ē|é|ě|è)"
#define FUZZY_I "(i|ī|í|ǐ|ì)"
#define FUZZY_O "(o|ō|ó|ǒ|ò)"
#define FUZZY_U "(u|ū|ú|ǔ|ù)"
#define FUZZY_NC_A "(?:a|ā|á|ǎ|à)"
#define FUZZY_NC_E "(?:e|ē|é|ě|è)"
#define FUZZY_NC_O "(?:o|ō|ó|ǒ|ò)"
#define FUZZY_NC_U "(?:u|ū|ú|ǔ|ù)"

  if (effective & kRimeFuzzy_F_to_H) {
    // Both canonical labial-velar (`fa->hua`, `fei->hui`, `fen->hun`,
    // `feng->hong`, `fo->huo`) and same-final (`fa->ha`, `fan->han`,
    // `fang->hang`, `fei->hei`, `fen->hen`, `feng->heng`, `fou->hou`, `fu->hu`)
    // mappings, supporting both ASCII and direct-toned UTF-8 syllables.
    add_initial("/^f(" FUZZY_NC_A "(?:n|ng)?|" FUZZY_NC_E
                "(?:i|n|ng)|" FUZZY_NC_O "u|" FUZZY_NC_U ")" FUZZY_SUFFIX
                "/@h$1$2/");
    add_initial("/^f" FUZZY_A "(n|ng)?" FUZZY_SUFFIX "/@hu$1$2$3/");
    add_initial("/^fei" FUZZY_SUFFIX "/@hui$1/");
    add_initial("/^fēi" FUZZY_SUFFIX "/@huī$1/");
    add_initial("/^féi" FUZZY_SUFFIX "/@huí$1/");
    add_initial("/^fěi" FUZZY_SUFFIX "/@huǐ$1/");
    add_initial("/^fèi" FUZZY_SUFFIX "/@huì$1/");
    add_initial("/^fen" FUZZY_SUFFIX "/@hun$1/");
    add_initial("/^fēn" FUZZY_SUFFIX "/@hūn$1/");
    add_initial("/^fén" FUZZY_SUFFIX "/@hún$1/");
    add_initial("/^fěn" FUZZY_SUFFIX "/@hǔn$1/");
    add_initial("/^fèn" FUZZY_SUFFIX "/@hùn$1/");
    add_initial("/^feng" FUZZY_SUFFIX "/@hong$1/");
    add_initial("/^fēng" FUZZY_SUFFIX "/@hōng$1/");
    add_initial("/^féng" FUZZY_SUFFIX "/@hóng$1/");
    add_initial("/^fěng" FUZZY_SUFFIX "/@hǒng$1/");
    add_initial("/^fèng" FUZZY_SUFFIX "/@hòng$1/");
    add_initial("/^f" FUZZY_O FUZZY_SUFFIX "/@hu$1$2/");
  }
  if (effective & kRimeFuzzy_H_to_F) {
    add_initial("/^h(" FUZZY_NC_A "(?:n|ng)?|" FUZZY_NC_E
                "(?:i|n|ng)|" FUZZY_NC_O "u|" FUZZY_NC_U ")" FUZZY_SUFFIX
                "/@f$1$2/");
    add_initial("/^hu" FUZZY_A "(n|ng)?" FUZZY_SUFFIX "/@f$1$2$3/");
    add_initial("/^hui" FUZZY_SUFFIX "/@fei$1/");
    add_initial("/^huī" FUZZY_SUFFIX "/@fēi$1/");
    add_initial("/^huí" FUZZY_SUFFIX "/@féi$1/");
    add_initial("/^huǐ" FUZZY_SUFFIX "/@fěi$1/");
    add_initial("/^huì" FUZZY_SUFFIX "/@fèi$1/");
    add_initial("/^hun" FUZZY_SUFFIX "/@fen$1/");
    add_initial("/^hūn" FUZZY_SUFFIX "/@fēn$1/");
    add_initial("/^hún" FUZZY_SUFFIX "/@fén$1/");
    add_initial("/^hǔn" FUZZY_SUFFIX "/@fěn$1/");
    add_initial("/^hùn" FUZZY_SUFFIX "/@fèn$1/");
    add_initial("/^hong" FUZZY_SUFFIX "/@feng$1/");
    add_initial("/^hōng" FUZZY_SUFFIX "/@fēng$1/");
    add_initial("/^hóng" FUZZY_SUFFIX "/@féng$1/");
    add_initial("/^hǒng" FUZZY_SUFFIX "/@fěng$1/");
    add_initial("/^hòng" FUZZY_SUFFIX "/@fèng$1/");
    add_initial("/^hu" FUZZY_O FUZZY_SUFFIX "/@f$1$2/");
  }
  if (effective & kRimeFuzzy_R_to_L) {
    add_initial("/^r/@l/");
  }
  if (effective & kRimeFuzzy_L_to_R) {
    // Restrict `l -> r` to finals compatible with Mandarin `r-` (excluding
    // palatal `lia/lian/liang/liao/lie/lin/ling/liu` and `lv/lve/lue/luè` so
    // double-pinyin empty slots like `rm`/`ry`/`rt` are never polluted).
    add_initial(
        "/^l((?:a|ā|á|ǎ|à)(?:n|ng|o)|(?:e|ē|é|ě|è)(?:n|ng)?|"
        "(?:i|ī|í|ǐ|ì)|(?:o|ō|ó|ǒ|ò)(?:ng|u)|(?:u|ū|ú|ǔ|ù)(?:n)?|"
        "u(?:a|ā|á|ǎ|à)(?:n)?|u(?:i|ī|í|ǐ|ì)|u(?:o|ō|ó|ǒ|ò))" FUZZY_SUFFIX
        "/@r$1$2/");
  }
  if (emitted_initial) {
    rules.emplace_back("xform/^@//");
  }

  // 2. Final nasal fuzzy rules (`an/ang`, `en/eng`, `in/ing`, `ian/iang`,
  // `uan/uang` are mutually orthogonal; leading `@` avoids redundant round-trip
  // derivation when bidirectional pairs are enabled, toned vowels are preserved
  // in `$2`, and `FUZZY_SUFFIX` preserves tone digits or auxiliary suffixes).
  if (effective & kRimeFuzzy_AN_to_ANG) {
    add_final("/^([bpmfdtnlgkhzcsr]h?)?" FUZZY_A "n" FUZZY_SUFFIX
              "/@$1$2ng$3/");
  }
  if (effective & kRimeFuzzy_ANG_to_AN) {
    add_final("/^([bpmfdtnlgkhzcsr]h?)?" FUZZY_A "ng" FUZZY_SUFFIX
              "/@$1$2n$3/");
  }
  if (effective & kRimeFuzzy_EN_to_ENG) {
    add_final("/^([bpmfdtnlgkhzcsrw]h?)?" FUZZY_E "n" FUZZY_SUFFIX
              "/@$1$2ng$3/");
  }
  if (effective & kRimeFuzzy_ENG_to_EN) {
    add_final("/^([bpmfdtnlgkhzcsrw]h?)?" FUZZY_E "ng" FUZZY_SUFFIX
              "/@$1$2n$3/");
  }
  if (effective & kRimeFuzzy_IN_to_ING) {
    add_final("/^([bpmfdtnljqxy])" FUZZY_I "n" FUZZY_SUFFIX "/@$1$2ng$3/");
  }
  if (effective & kRimeFuzzy_ING_to_IN) {
    add_final("/^([bpmfdtnljqxy])" FUZZY_I "ng" FUZZY_SUFFIX "/@$1$2n$3/");
  }
  if (effective & kRimeFuzzy_IAN_to_IANG) {
    add_final("/^([bpmfdtnljqx]i|y)" FUZZY_A "n" FUZZY_SUFFIX "/@$1$2ng$3/");
  }
  if (effective & kRimeFuzzy_IANG_to_IAN) {
    add_final("/^([bpmfdtnljqx]i|y)" FUZZY_A "ng" FUZZY_SUFFIX "/@$1$2n$3/");
  }
  if (effective & kRimeFuzzy_UAN_to_UANG) {
    add_final("/^([dtnlgkhzcsr]h?u|w)" FUZZY_A "n" FUZZY_SUFFIX "/@$1$2ng$3/");
  }
  if (effective & kRimeFuzzy_UANG_to_UAN) {
    add_final("/^([dtnlgkhzcsr]h?u|w)" FUZZY_A "ng" FUZZY_SUFFIX "/@$1$2n$3/");
  }

#undef FUZZY_NC_U
#undef FUZZY_NC_O
#undef FUZZY_NC_E
#undef FUZZY_NC_A
#undef FUZZY_U
#undef FUZZY_O
#undef FUZZY_I
#undef FUZZY_E
#undef FUZZY_A
#undef FUZZY_SUFFIX
  if (emitted_final) {
    rules.emplace_back("xform/^@//");
  }

  return rules;
}

size_t FindAlgebraInsertPosition(const an<ConfigList>& algebra) {
  if (!algebra) {
    return 0;
  }

  // Scan the leading `{erase, xform, xlit}` preamble (strictly before any
  // `abbrev`, `derive`, `fuzz`, or `reorder`) to locate a tone-stripping `xlit`
  // anchor (such as wanxiang's `xlit/āáǎà...ńňǹḿ/aaaa...nnnm/`, which may be
  // preceded by neutral-tone tagging rules like `xform/^([a-z]+)$/$1④/`).
  size_t preamble_end = 0;
  size_t last_tone_xlit_idx = algebra->size();
  for (; preamble_end < algebra->size(); ++preamble_end) {
    auto val = algebra->GetValueAt(preamble_end);
    if (!val) {
      break;
    }
    const ParsedAlgebraFormula f = ParseAlgebraFormula(val->str());
    if (!f.valid) {
      break;
    }
    if (f.op != "erase" && f.op != "xform" && f.op != "xlit") {
      break;
    }
    if (f.op == "xlit" && HasMandarinDiacritic(f.lhs) &&
        !HasNonAsciiByte(f.rhs)) {
      last_tone_xlit_idx = preamble_end;
    }
  }

  size_t pos = 0;
  if (last_tone_xlit_idx < preamble_end) {
    pos = last_tone_xlit_idx + 1;
    // Also advance past any immediately following `erase` or non-ASCII-to-ASCII
    // tone-marker finalizers (e.g. wanxiang's `xlit/①②③④/7890`).
    for (; pos < preamble_end; ++pos) {
      const ParsedAlgebraFormula f =
          ParseAlgebraFormula(algebra->GetValueAt(pos)->str());
      if (f.op == "erase") {
        continue;
      }
      if ((f.op == "xlit" || f.op == "xform") && HasNonAsciiByte(f.lhs) &&
          !HasNonAsciiByte(f.rhs)) {
        continue;
      }
      break;
    }
    return pos;
  }

  // Fallback for pre-normalized ASCII schemas (`luna_pinyin`, `rime_ice`, etc.)
  // or direct toned double-pinyin schemas without a tone-stripping `xlit`:
  // advance only across leading `erase` rules and pure diacritic/marker
  // normalizers that do not introduce double-pinyin placeholders.
  for (; pos < preamble_end; ++pos) {
    const ParsedAlgebraFormula f =
        ParseAlgebraFormula(algebra->GetValueAt(pos)->str());
    if (f.op == "erase") {
      continue;
    }
    if ((f.op == "xlit" || f.op == "xform") && HasNonAsciiByte(f.lhs) &&
        !HasDoublePinyinPlaceholder(f.rhs)) {
      continue;
    }
    break;
  }
  return pos;
}

std::string NormalizeMandarinBaseSyllable(std::string_view token) {
  std::string out;
  out.reserve(token.size());
  for (size_t i = 0; i < token.size();) {
    const unsigned char c = static_cast<unsigned char>(token[i]);
    if (c >= 'a' && c <= 'z') {
      out.push_back(static_cast<char>(c));
      ++i;
      continue;
    }
    if (c >= 'A' && c <= 'Z') {
      out.push_back(static_cast<char>(c - 'A' + 'a'));
      ++i;
      continue;
    }
    if (i + 1 < token.size()) {
      const unsigned char b1 = static_cast<unsigned char>(token[i + 1]);
      // Skip UTF-8 Combining Diacritical Marks (U+0300..U+036F: CC 80..BF,
      // CD 80..AF) attached to preceding base letters such as `m̀` or `n̄g`.
      if (!out.empty() && ((c == 0xCCu && (b1 & 0xC0u) == 0x80u) ||
                           (c == 0xCDu && b1 >= 0x80u && b1 <= 0xAFu))) {
        i += 2;
        continue;
      }
      const char mapped = DecodeUtf8MandarinVowel2(c, b1);
      if (mapped != '\0') {
        out.push_back(mapped);
        i += 2;
        continue;
      }
    }
    // Precomposed 3-byte `ḿ` (U+1E3F: E1 B8 BF).
    if (c == 0xE1u && i + 2 < token.size() &&
        static_cast<unsigned char>(token[i + 1]) == 0xB8u &&
        static_cast<unsigned char>(token[i + 2]) == 0xBFu) {
      out.push_back('m');
      i += 3;
      continue;
    }
    // Stop at tone digits (`1`..`5`/`7`..`0`), auxiliary-code delimiters (`;`,
    // `[`), or any other non-letter suffix.
    break;
  }
  return out;
}

bool IsStandardMandarinSyllable(std::string_view base_syllable) {
  return std::binary_search(std::begin(kMandarinSyllables),
                            std::end(kMandarinSyllables), base_syllable);
}

bool IsMandarinPinyinSchema(const an<ConfigResource>& resource,
                            std::string* out_dict_name,
                            std::string* out_translator_ns) {
  if (!resource || !resource->loaded) {
    return false;
  }
  auto root = As<ConfigMap>(**resource);
  if (!root) {
    return false;
  }
  auto speller = As<ConfigMap>(root->Get("speller"));
  if (!speller) {
    return false;
  }
  auto algebra = As<ConfigList>(speller->Get("algebra"));
  if (!algebra || algebra->empty()) {
    return false;
  }
  std::string primary_ns;
  std::string dict_name;
  if (!ResolvePrimaryScriptTranslator(root.get(), &primary_ns, &dict_name)) {
    return false;
  }
  if (!IsMandarinPinyinDictionary(dict_name)) {
    return false;
  }
  if (out_dict_name) {
    *out_dict_name = std::move(dict_name);
  }
  if (out_translator_ns) {
    *out_translator_ns = std::move(primary_ns);
  }
  return true;
}

}  // namespace rime::fuzzy
