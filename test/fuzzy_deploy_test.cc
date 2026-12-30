// Copyright RIME Developers. Distributed under the BSD License.

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>
#include <rime/config.h>
#include <rime_api.h>

#include "fuzzy_deploy_api.h"
#include "fuzzy_rules.h"

namespace {

namespace fs = std::filesystem;

class ScopedTempDir {
 public:
  explicit ScopedTempDir(const std::string& tag) {
    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    path_ = fs::temp_directory_path() /
            ("rime_fuzzy_test_" + tag + "_" + std::to_string(stamp));
    std::error_code ec;
    fs::remove_all(path_, ec);
    fs::create_directories(path_ / "shared");
    fs::create_directories(path_ / "user");
  }

  ~ScopedTempDir() {
    std::error_code ec;
    fs::remove_all(path_, ec);
  }

  const fs::path& root() const { return path_; }
  fs::path shared_dir() const { return path_ / "shared"; }
  fs::path user_dir() const { return path_ / "user"; }
  fs::path staging_dir() const { return path_ / "user" / "build"; }

 private:
  fs::path path_;
};

class ScopedFuzzyMaskReset {
 public:
  ~ScopedFuzzyMaskReset() { hamster::clear_fuzzy_pinyin_override(); }
};

void WriteTextFile(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
  ASSERT_TRUE(out.is_open()) << "failed to write: " << path;
  out << content;
}

std::string ReadTextFile(const fs::path& path) {
  std::ifstream in(path.c_str(), std::ios::binary);
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

class ScopedRimeInstance {
 public:
  ScopedRimeInstance(const ScopedTempDir& dir, const char* const* modules)
      : shared_(dir.shared_dir().string()),
        user_(dir.user_dir().string()),
        prebuilt_((dir.shared_dir() / "build").string()),
        staging_(dir.staging_dir().string()) {
    RIME_STRUCT(RimeTraits, traits);
    traits.shared_data_dir = shared_.c_str();
    traits.user_data_dir = user_.c_str();
    traits.prebuilt_data_dir = prebuilt_.c_str();
    traits.staging_dir = staging_.c_str();
    traits.app_name = "rime.fuzzy.unit";
    traits.modules = const_cast<const char**>(modules);
    rime_get_api()->initialize(&traits);
  }

  ~ScopedRimeInstance() { rime_get_api()->finalize(); }

 private:
  std::string shared_;
  std::string user_;
  std::string prebuilt_;
  std::string staging_;
};

std::vector<std::string> QueryCandidates(RimeSessionId session,
                                         const std::string& keys) {
  auto* api = rime_get_api();
  api->clear_composition(session);
  api->simulate_key_sequence(session, keys.c_str());

  std::vector<std::string> out;
  RimeCandidateListIterator iter{};
  if (api->candidate_list_begin(session, &iter)) {
    while (api->candidate_list_next(&iter)) {
      if (iter.candidate.text) {
        out.emplace_back(iter.candidate.text);
      }
    }
    api->candidate_list_end(&iter);
  }
  api->clear_composition(session);
  return out;
}

bool ContainsCandidate(const std::vector<std::string>& cands,
                       const std::string& target) {
  return std::find(cands.begin(), cands.end(), target) != cands.end();
}

int CandidateIndex(const std::vector<std::string>& cands,
                   const std::string& target) {
  auto it = std::find(cands.begin(), cands.end(), target);
  return it == cands.end() ? -1 : static_cast<int>(it - cands.begin());
}

void WriteStandardMandarinBaseDict(const fs::path& dir) {
  WriteTextFile(dir / "cn_dicts" / "base.dict.yaml",
                R"YAML(# Rime dictionary
---
name: cn_dicts/base
version: "1.0"
sort: by_weight
...
张	zhang	100
脏	zang	100
装	zhuang	100
南	nan	100
兰	lan	100
嫩	nen	100
灰	hui	100
飞	fei	80
昏	hun	100
分	fen	80
风	feng	100
红	hong	90
花	hua	100
发	fa	80
班	ban	100
帮	bang	80
连	lian	100
良	liang	80
弯	wan	100
汪	wang	80
音	yin	100
英	ying	80
日	ri	100
里	li	80
春	chun	100
村	cun	80
山	shan	100
三	san	80
)YAML");

  WriteTextFile(dir / "test_pinyin.dict.yaml",
                R"YAML(# Rime dictionary with import_tables (rime_ice style)
---
name: test_pinyin
version: "1.0"
sort: by_weight
import_tables:
  - cn_dicts/base
...
)YAML");
}

void WriteFullPinyinSchema(const fs::path& dir) {
  WriteTextFile(dir / "test_pinyin.schema.yaml",
                R"YAML(# Rime schema
schema:
  schema_id: test_pinyin
  name: 测试全拼
  version: "1.0"

engine:
  processors:
    - speller
    - selector
    - express_editor
  segmentors:
    - abc_segmentor
    - fallback_segmentor
  translators:
    - script_translator

speller:
  alphabet: zyxwvutsrqponmlkjihgfedcba
  delimiter: " '"
  algebra:
    - erase/^xx$/
    - abbrev/^([a-z]).+$/$1/
    - abbrev/^([zcs]h).+$/$1/

translator:
  dictionary: test_pinyin
  enable_user_dict: false
)YAML");
}

void WriteFlypySchemaSharingDict(const fs::path& dir) {
  // Intentionally omits `translator/prism` while sharing `test_pinyin`
  // dictionary to verify automatic prism isolation (`test_flypy.prism.bin`).
  WriteTextFile(dir / "test_flypy.schema.yaml",
                R"YAML(# Rime schema
schema:
  schema_id: test_flypy
  name: 测试小鹤双拼
  version: "1.0"

engine:
  processors:
    - speller
    - selector
    - express_editor
  segmentors:
    - abc_segmentor
    - fallback_segmentor
  translators:
    - script_translator

speller:
  alphabet: zyxwvutsrqponmlkjihgfedcba
  delimiter: " '"
  algebra:
    - erase/^xx$/
    - derive/^([jqxy])u$/$1v/
    - derive/^([aoe])([ioun])$/$1$1$2/
    - xform/^([aoe])(ng)?$/$1$1$2/
    - xform/iu$/Ⓠ/
    - xform/(.)ei$/$1Ⓦ/
    - xform/uan$/Ⓡ/
    - xform/[uv]e$/Ⓣ/
    - xform/un$/Ⓨ/
    - xform/^sh/Ⓤ/
    - xform/^ch/Ⓘ/
    - xform/^zh/Ⓥ/
    - xform/uo$/Ⓞ/
    - xform/ie$/Ⓟ/
    - xform/(.)i?ong$/$1Ⓢ/
    - xform/ing$|uai$/Ⓚ/
    - xform/(.)ai$/$1Ⓓ/
    - xform/(.)en$/$1Ⓕ/
    - xform/(.)eng$/$1Ⓖ/
    - xform/[iu]ang$/Ⓛ/
    - xform/(.)ang$/$1Ⓗ/
    - xform/ian$/Ⓜ/
    - xform/(.)an$/$1Ⓙ/
    - xform/(.)ou$/$1Ⓩ/
    - xform/[iu]a$/Ⓧ/
    - xform/iao$/Ⓝ/
    - xform/(.)ao$/$1Ⓒ/
    - xform/ui$/Ⓥ/
    - xform/in$/Ⓑ/
    - xlit/ⓆⓌⓇⓉⓎⓊⒾⓄⓅⓈⒹⒻⒼⒽⒿⓀⓁⓏⓍⒸⓋⒷⓃⓂ/qwrtyuiopsdfghjklzxcvbnm/

translator:
  dictionary: test_pinyin
  enable_user_dict: false
)YAML");
}

TEST(FuzzyRulesUnitTest, FindsCanonicalAlgebraInsertPosition) {
  auto list = rime::New<rime::ConfigList>();
  list->Append(rime::New<rime::ConfigValue>("erase/^xx$/"));
  list->Append(rime::New<rime::ConfigValue>("erase/^hm$/"));
  list->Append(rime::New<rime::ConfigValue>(
      "xlit/āáǎàōóǒòēéěèīíǐìūúǔùǖǘǚǜü/aaaaooooeeeeiiiiuuuuvvvvv/"));
  // Double-pinyin rule with ASCII LHS and Unicode circled-letter RHS: fuzzy
  // rules MUST be inserted BEFORE this rule, not after!
  list->Append(rime::New<rime::ConfigValue>("xform/^([aoe].*)$/Ⓞ$1/"));
  list->Append(rime::New<rime::ConfigValue>("abbrev/^([a-z]).+$/$1/"));

  EXPECT_EQ(rime::fuzzy::FindAlgebraInsertPosition(list), 3u);
}

TEST(FuzzyRulesUnitTest, NormalizesTonedAndAuxAnnotatedSyllables) {
  EXPECT_EQ(rime::fuzzy::NormalizeMandarinBaseSyllable("zhāng;ab"), "zhang");
  EXPECT_EQ(rime::fuzzy::NormalizeMandarinBaseSyllable("fēng[xy"), "feng");
  EXPECT_EQ(rime::fuzzy::NormalizeMandarinBaseSyllable("zhong1"), "zhong");
  EXPECT_EQ(rime::fuzzy::NormalizeMandarinBaseSyllable("lǚ"), "lv");
  EXPECT_EQ(rime::fuzzy::NormalizeMandarinBaseSyllable("ḿ"), "m");
  EXPECT_EQ(rime::fuzzy::NormalizeMandarinBaseSyllable("m̀"), "m");
  EXPECT_EQ(rime::fuzzy::NormalizeMandarinBaseSyllable("n̄g"), "ng");
  EXPECT_EQ(rime::fuzzy::NormalizeMandarinBaseSyllable("ǹg"), "ng");
  EXPECT_TRUE(rime::fuzzy::IsStandardMandarinSyllable("zhang"));
  EXPECT_TRUE(rime::fuzzy::IsStandardMandarinSyllable("shuang"));
  EXPECT_FALSE(rime::fuzzy::IsStandardMandarinSyllable("hello"));
  EXPECT_FALSE(rime::fuzzy::IsStandardMandarinSyllable("gwok"));
}

TEST(FuzzyDeployIntegrationTest,
     BakesFuzzyIntoBuildArtifactsWithoutTouchingUserYamlOrRuntime) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("full_pinyin");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_pinyin
menu:
  page_size: 5
)YAML");
  WriteStandardMandarinBaseDict(sandbox.user_dir());
  WriteFullPinyinSchema(sandbox.user_dir());

  const std::string custom_yaml_content =
      "# User manual comment MUST NOT be touched!\n"
      "patch:\n"
      "  menu/page_size: 9\n";
  const fs::path schema_yaml_path =
      sandbox.user_dir() / "test_pinyin.schema.yaml";
  const fs::path custom_yaml_path =
      sandbox.user_dir() / "test_pinyin.custom.yaml";
  WriteTextFile(custom_yaml_path, custom_yaml_content);
  const std::string original_schema_yaml = ReadTextFile(schema_yaml_path);

  // Phase 1 (Main App Deploy): set fuzzy mask in memory and run Rime deploy.
  hamster::set_fuzzy_pinyin_mask(
      hamster::kFuzzy_ZH_to_Z | hamster::kFuzzy_Z_to_ZH |
      hamster::kFuzzy_N_to_L | hamster::kFuzzy_H_to_F |
      hamster::kFuzzy_ENG_to_EN | hamster::kFuzzy_AN_to_ANG);

  {
    const char* kDeployModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kDeployModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  // Verify user source YAML files are 100% untouched (byte-for-byte identical)
  // and no extra `.yaml` or `.json` files were polluted into user_dir.
  EXPECT_EQ(ReadTextFile(schema_yaml_path), original_schema_yaml);
  EXPECT_EQ(ReadTextFile(custom_yaml_path), custom_yaml_content);
  EXPECT_FALSE(fs::exists(sandbox.user_dir() / "hamster_fuzzy_pinyin.yaml"));
  EXPECT_FALSE(fs::exists(sandbox.user_dir() / "hamster_fuzzy_pinyin.json"));

  // Verify compiled `build/test_pinyin.schema.yaml` contains injected algebra
  // AND preserves the user's own `.custom.yaml` patch (`menu/page_size: 9`).
  const fs::path built_schema_path =
      sandbox.staging_dir() / "test_pinyin.schema.yaml";
  ASSERT_TRUE(fs::exists(built_schema_path));
  rime::Config built_cfg;
  ASSERT_TRUE(built_cfg.LoadFromFile(built_schema_path));
  int page_size = 0;
  EXPECT_TRUE(built_cfg.GetInt("menu/page_size", &page_size));
  EXPECT_EQ(page_size, 9);

  auto algebra = built_cfg.GetList("speller/algebra");
  ASSERT_NE(algebra, nullptr);
  ASSERT_GE(algebra->size(), 4u);
  EXPECT_EQ(algebra->GetValueAt(0)->str(), "erase/^xx$/");
  EXPECT_EQ(algebra->GetValueAt(1)->str(), "derive/^zh/@z/");

  // Phase 2 (Keyboard Extension Runtime): reset mask to 0 and start Rime
  // WITHOUT loading the `fuzzy` module at all! Everything must work purely
  // from the deployed `build/` artifacts.
  hamster::set_fuzzy_pinyin_mask(0);
  {
    const char* kRuntimeOnlyModules[] = {"default", nullptr};
    ScopedRimeInstance keyboard_rime(sandbox, kRuntimeOnlyModules);
    auto* api = rime_get_api();
    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);
    ASSERT_TRUE(api->select_schema(session, "test_pinyin"));

    // 1. Both exact ("脏") and fuzzy ("张") candidates are produced cleanly,
    //    with ranking handled directly by the Rime engine's dictionary weights.
    const auto zang_cands = QueryCandidates(session, "zang");
    ASSERT_TRUE(ContainsCandidate(zang_cands, "脏"));
    ASSERT_TRUE(ContainsCandidate(zang_cands, "张"));

    // 2. Virtual syllables not in base dictionary (`zuang` -> `zhuang`, `len`
    // -> `nen`) work natively.
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zuang"), "装"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "len"), "嫩"));

    // 3. `h -> f` exact syllable mappings (`hui -> fei`, `hun -> fen`, `hong
    // -> feng`, `hua -> fa`).
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fei"), "灰"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fa"), "花"));

    // 4. `eng -> en` (`feng -> fen`).
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fen"), "风"));

    // 5. `an -> ang` orthogonality: `ban` matches via `"bang"`, while `lian`
    // ("连") and `wan` ("弯") are NOT matched via `"liang"` / `"wang"` because
    // `IAN_to_IANG` and `UAN_to_UANG` were left OFF.
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "bang"), "班"));
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "liang"), "连"));
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "wang"), "弯"));

    api->destroy_session(session);
  }
}

TEST(FuzzyDeployIntegrationTest,
     SupportsDoublePinyinAndIsolatesSharedDictionaryPrism) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("double_pinyin");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_pinyin
  - schema: test_flypy
)YAML");
  WriteStandardMandarinBaseDict(sandbox.user_dir());
  WriteFullPinyinSchema(sandbox.user_dir());
  WriteFlypySchemaSharingDict(sandbox.user_dir());

  hamster::set_fuzzy_pinyin_mask(hamster::kFuzzy_ZH_to_Z |
                                 hamster::kFuzzy_N_to_L |
                                 hamster::kFuzzy_H_to_F);

  {
    const char* kDeployModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kDeployModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  // Verify `test_flypy` automatically received an isolated
  // `test_flypy.prism.bin` without clobbering `test_pinyin.prism.bin`.
  EXPECT_TRUE(fs::exists(sandbox.staging_dir() / "test_pinyin.prism.bin"));
  EXPECT_TRUE(fs::exists(sandbox.staging_dir() / "test_flypy.prism.bin"));

  // Runtime without `fuzzy` module loaded:
  hamster::set_fuzzy_pinyin_mask(0);
  {
    const char* kRuntimeOnlyModules[] = {"default", nullptr};
    ScopedRimeInstance keyboard_rime(sandbox, kRuntimeOnlyModules);
    auto* api = rime_get_api();
    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);
    ASSERT_TRUE(api->select_schema(session, "test_flypy"));

    // In Flypy:
    // - `zhang` is normally `vh`; with `zh -> z`, `zang` (`zh`) matches "张"!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zh"), "张"));
    // - `zhuang` is normally `vl`; with `zh -> z`, virtual `zuang` (`zl`)
    //   matches "装"!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zl"), "装"));
    // - `nen` is normally `nf`; with `n -> l`, virtual `len` (`lf`) matches
    // "嫩"!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "lf"), "嫩"));
    // - `hui` is normally `hw`; with `h -> f`, `fei` (`fw`) matches "灰"!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fw"), "灰"));

    api->destroy_session(session);
  }
}

TEST(FuzzyDeployIntegrationTest,
     SupportsTonedAndAuxiliaryAnnotatedWanxiangStyleSchemas) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("wanxiang_aux");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_wanxiang
)YAML");
  WriteTextFile(sandbox.user_dir() / "test_wanxiang.dict.yaml",
                R"YAML(# Rime dictionary with toned vowels and auxiliary codes
---
name: test_wanxiang
version: "1.0"
sort: by_weight
...
张	zhāng;ab	100
风	fēng;cd	100
南	nán;ef	100
)YAML");
  WriteTextFile(sandbox.user_dir() / "test_wanxiang.schema.yaml",
                R"YAML(# Rime schema
schema:
  schema_id: test_wanxiang
  name: 测试带调辅码
  version: "1.0"

engine:
  processors:
    - speller
    - selector
    - express_editor
  segmentors:
    - abc_segmentor
    - fallback_segmentor
  translators:
    - script_translator

speller:
  alphabet: "zyxwvutsrqponmlkjihgfedcba;"
  delimiter: " '"
  algebra:
    - erase/^xx$/
    - xlit/āáǎàōóǒòēéěèīíǐìūúǔùǖǘǚǜü/aaaaooooeeeeiiiiuuuuvvvvv/
    - derive/^([a-z]+);.+$/$1/

translator:
  dictionary: test_wanxiang
  enable_user_dict: false
)YAML");

  hamster::set_fuzzy_pinyin_mask(hamster::kFuzzy_ZH_to_Z |
                                 hamster::kFuzzy_ENG_to_EN);

  {
    const char* kDeployModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kDeployModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  hamster::set_fuzzy_pinyin_mask(0);
  {
    const char* kRuntimeOnlyModules[] = {"default", nullptr};
    ScopedRimeInstance keyboard_rime(sandbox, kRuntimeOnlyModules);
    auto* api = rime_get_api();
    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);
    ASSERT_TRUE(api->select_schema(session, "test_wanxiang"));

    // Both plain fuzzy spelling AND fuzzy spelling + auxiliary code work!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zang"), "张"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zang;ab"), "张"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fen"), "风"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fen;cd"), "风"));

    api->destroy_session(session);
  }
}

TEST(FuzzyDeployIntegrationTest, ExemptsEnglishAndShapeCodeSchemas) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("exempt_non_pinyin");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_pinyin
  - schema: melt_eng
  - schema: easy_en_script
  - schema: test_shape
)YAML");
  WriteStandardMandarinBaseDict(sandbox.user_dir());
  WriteFullPinyinSchema(sandbox.user_dir());

  // 1. `melt_eng` (table_translator English schema with algebra)
  WriteTextFile(sandbox.user_dir() / "melt_eng.dict.yaml",
                R"YAML(---
name: melt_eng
version: "1.0"
...
in	in	100
ing	ing	100
open	open	100
)YAML");
  WriteTextFile(sandbox.user_dir() / "melt_eng.schema.yaml",
                R"YAML(schema:
  schema_id: melt_eng
  name: English Table
engine:
  processors: [speller, selector, express_editor]
  segmentors: [abc_segmentor, fallback_segmentor]
  translators: [table_translator]
speller:
  alphabet: zyxwvutsrqponmlkjihgfedcbaABCDEFGHIJKLMNOPQRSTUVWXYZ
  algebra:
    - derive/^([A-Z])/\L$1/
translator:
  dictionary: melt_eng
  enable_sentence: false
  enable_user_dict: false
)YAML");

  // 2. `easy_en_script` (script_translator English schema whose short words
  // like `he`, `sun`, `man`, `in` must STILL be rejected because text is
  // ASCII!)
  WriteTextFile(sandbox.user_dir() / "easy_en_script.dict.yaml",
                R"YAML(---
name: easy_en_script
version: "1.0"
...
he	he	100
sun	sun	100
man	man	100
in	in	100
ing	ing	100
)YAML");
  WriteTextFile(sandbox.user_dir() / "easy_en_script.schema.yaml",
                R"YAML(schema:
  schema_id: easy_en_script
  name: English Script
engine:
  processors: [speller, selector, express_editor]
  segmentors: [abc_segmentor, fallback_segmentor]
  translators: [script_translator]
speller:
  alphabet: zyxwvutsrqponmlkjihgfedcba
  algebra:
    - erase/^xx$/
translator:
  dictionary: easy_en_script
  enable_user_dict: false
)YAML");

  // 3. `test_shape` (shape-code table_translator with CJK characters)
  WriteTextFile(sandbox.user_dir() / "test_shape.dict.yaml",
                R"YAML(---
name: test_shape
version: "1.0"
...
工	aaaa	100
木	ssss	100
)YAML");
  WriteTextFile(sandbox.user_dir() / "test_shape.schema.yaml",
                R"YAML(schema:
  schema_id: test_shape
  name: 形码测试
engine:
  processors: [speller, selector, express_editor]
  segmentors: [abc_segmentor, fallback_segmentor]
  translators: [table_translator]
speller:
  alphabet: zyxwvutsrqponmlkjihgfedcba
  algebra:
    - abbrev/^([a-z]).+$/$1/
translator:
  dictionary: test_shape
  enable_user_dict: false
)YAML");

  hamster::set_fuzzy_pinyin_mask(kRimeFuzzy_AllValidMask);
  {
    const char* kDeployModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kDeployModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  // Mandarin schema received fuzzy rules, while all 3 non-Mandarin schemas did
  // not.
  rime::Config pinyin_built;
  ASSERT_TRUE(pinyin_built.LoadFromFile(sandbox.staging_dir() /
                                        "test_pinyin.schema.yaml"));
  EXPECT_GT(pinyin_built.GetListSize("speller/algebra"), 3u);

  for (const char* non_pinyin : {"melt_eng", "easy_en_script", "test_shape"}) {
    rime::Config cfg;
    ASSERT_TRUE(cfg.LoadFromFile(sandbox.staging_dir() /
                                 (std::string(non_pinyin) + ".schema.yaml")));
    EXPECT_EQ(cfg.GetListSize("speller/algebra"), 1u)
        << "unexpected fuzzy injection in: " << non_pinyin;
  }
}

TEST(FuzzyDeployIntegrationTest,
     RebuildsCleanlyWhenMaskChangesOrClearsWithoutYamlEdits) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("redeploy_toggle");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_pinyin
)YAML");
  WriteStandardMandarinBaseDict(sandbox.user_dir());
  WriteFullPinyinSchema(sandbox.user_dir());

  const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
  ScopedRimeInstance rime_inst(sandbox, kModules);
  auto* api = rime_get_api();

  // Round 1: Enable `ZH_to_Z`.
  hamster::set_fuzzy_pinyin_mask(hamster::kFuzzy_ZH_to_Z);
  ASSERT_TRUE(api->deploy());

  // Keep a live session open across subsequent deployments to verify in-memory
  // ConfigComponent cache invalidation and refresh work seamlessly.
  RimeSessionId live_session = api->create_session();
  ASSERT_NE(live_session, 0u);
  ASSERT_TRUE(ContainsCandidate(QueryCandidates(live_session, "zang"), "张"));
  EXPECT_FALSE(ContainsCandidate(QueryCandidates(live_session, "lan"), "南"));

  // Round 2: Switch mask to `N_to_L` (without touching any YAML file on disk).
  hamster::set_fuzzy_pinyin_mask(hamster::kFuzzy_N_to_L);
  ASSERT_TRUE(api->deploy());
  api->destroy_session(live_session);

  RimeSessionId session2 = api->create_session();
  ASSERT_NE(session2, 0u);
  EXPECT_FALSE(ContainsCandidate(QueryCandidates(session2, "zang"), "张"));
  EXPECT_TRUE(ContainsCandidate(QueryCandidates(session2, "lan"), "南"));

  // Round 3: Turn ALL fuzzy pinyin OFF (`mask = 0`) and redeploy.
  hamster::set_fuzzy_pinyin_mask(0);
  ASSERT_TRUE(api->deploy());
  api->destroy_session(session2);

  RimeSessionId session3 = api->create_session();
  ASSERT_NE(session3, 0u);
  EXPECT_FALSE(ContainsCandidate(QueryCandidates(session3, "zang"), "张"));
  EXPECT_FALSE(ContainsCandidate(QueryCandidates(session3, "lan"), "南"));
  EXPECT_TRUE(ContainsCandidate(QueryCandidates(session3, "zhang"), "张"));
  EXPECT_TRUE(ContainsCandidate(QueryCandidates(session3, "nan"), "南"));
  api->destroy_session(session3);
}

TEST(FuzzyDeployIntegrationTest,
     EmitsStandardDeriveRulesAndWorksWithCorrectionPlugin) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("derive_and_correction");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_pinyin
)YAML");
  WriteStandardMandarinBaseDict(sandbox.user_dir());
  WriteFullPinyinSchema(sandbox.user_dir());

  // Load `plugins` when available so external plugins (such as `correction`)
  // are registered alongside `fuzzy`.
  const char* kModules[] = {"default", "plugins",    "deployer",
                            "fuzzy",   "correction", nullptr};
  ScopedRimeInstance rime_inst(sandbox, kModules);
  auto* api = rime_get_api();
  auto set_active_mask = [&](uint32_t mask) {
    hamster::set_fuzzy_pinyin_mask(mask);
    if (RimeModule* mod = api->find_module("fuzzy"); mod && mod->get_api) {
      auto* mod_api = reinterpret_cast<RimeFuzzyDeployApi*>(mod->get_api());
      if (RIME_PROVIDED(mod_api, set_fuzzy_pinyin_mask)) {
        mod_api->set_fuzzy_pinyin_mask(mask);
      }
    }
  };

  set_active_mask(hamster::kFuzzy_ZH_to_Z);
  ASSERT_TRUE(api->deploy());
  {
    rime::Config built;
    ASSERT_TRUE(
        built.LoadFromFile(sandbox.staging_dir() / "test_pinyin.schema.yaml"));
    auto alg = built.GetList("speller/algebra");
    ASSERT_NE(alg, nullptr);
    ASSERT_GE(alg->size(), 2u);
    EXPECT_EQ(alg->GetValueAt(1)->str(), "derive/^zh/@z/");
  }

  // If `correction` plugin is active, verify touch-model artifact was also
  // generated cleanly against the fuzzy-injected prism and queries succeed.
  if (api->find_module("correction") != nullptr) {
    bool found_touch_model = false;
    for (const auto& entry : fs::directory_iterator(sandbox.staging_dir())) {
      const std::string fname = entry.path().filename().string();
      if (fname.find(".touch-model.bin") != std::string::npos) {
        found_touch_model = true;
        break;
      }
    }
    EXPECT_TRUE(found_touch_model);
  }

  RimeSessionId session = api->create_session();
  ASSERT_NE(session, 0u);
  EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zang"), "张"));
  api->destroy_session(session);
  set_active_mask(0);
}

TEST(FuzzyDeployIntegrationTest,
     SupportsWanxiangMultiStepToneExtractionFullAndDoublePinyin) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("wanxiang_real_preamble");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: wx_full
  - schema: wx_flypy
)YAML");
  WriteTextFile(sandbox.user_dir() / "wx_toned.dict.yaml",
                R"YAML(---
name: wx_toned
version: "LTS"
sort: by_weight
...
张	zhāng	100
脏	zāng	80
风	fēng	100
分	fēn	80
灰	huī	100
花	huā	100
汉	hàn	100
饭	fàn	80
良	liáng	100
连	lián	80
)YAML");

  // Exact replica of `wanxiang_algebra.yaml` preamble (including ASCII-LHS
  // neutral-tone tagger `xform/^([a-z]+)$/$1④/` before `xlit` tone stripping,
  // and trailing-slash-omitted `xlit/①②③④/7890`).
  WriteTextFile(sandbox.user_dir() / "wx_full.schema.yaml",
                R"YAML(schema:
  schema_id: wx_full
  name: 万象全拼测试
engine:
  processors: [speller, selector, express_editor]
  segmentors: [abc_segmentor, fallback_segmentor]
  translators: [script_translator]
speller:
  alphabet: zyxwvutsrqponmlkjihgfedcba7890
  delimiter: " '"
  algebra:
    - xform/Ⅰ//
    - xform/^([a-z]+)$/$1④/
    - xform/(ā|ē|ī|ō|ū|ǖ)([a-z]*)$/$1$2①/
    - xform/(á|é|í|ó|ú|ǘ|ń|ḿ)([a-z]*)$/$1$2②/
    - xform/(ǎ|ě|ǐ|ǒ|ǔ|ǚ|ň)([a-z]*)$/$1$2③/
    - xform/(à|è|ì|ò|ù|ǜ|ǹ)([a-z]*)$/$1$2④/
    - xform/m̄([a-z]*)$/m$1①/
    - xform/m̀([a-z]*)$/m$1④/
    - xlit/āáǎàēéěèīíǐìōóǒòūúǔùüǖǘǚǜńňǹḿ/aaaaeeeeiiiioooouuuuvvvvvnnnm/
    - xlit/①②③④/7890
    - xform/^ng(\d)/eng$1/
    - xform/^n(\d)/en$1/
    - xform/^m(\d)/me$1/
    - abbrev/^([zcs]h).+$/$1/
    - abbrev/^([qwrtypsdfghjklzxcbnm]).+$/$1/
    - derive/(.+)(\d)/$1/
translator:
  dictionary: wx_toned
  prism: wx_full
  enable_user_dict: false
)YAML");

  WriteTextFile(sandbox.user_dir() / "wx_flypy.schema.yaml",
                R"YAML(schema:
  schema_id: wx_flypy
  name: 万象小鹤测试
engine:
  processors: [speller, selector, express_editor]
  segmentors: [abc_segmentor, fallback_segmentor]
  translators: [script_translator]
speller:
  alphabet: zyxwvutsrqponmlkjihgfedcba7890
  delimiter: " '"
  algebra:
    - xform/Ⅲ//
    - xform/^([a-z]+)$/$1④/
    - xform/(ā|ē|ī|ō|ū|ǖ)([a-z]*)$/$1$2①/
    - xform/(á|é|í|ó|ú|ǘ|ń|ḿ)([a-z]*)$/$1$2②/
    - xform/(ǎ|ě|ǐ|ǒ|ǔ|ǚ|ň)([a-z]*)$/$1$2③/
    - xform/(à|è|ì|ò|ù|ǜ|ǹ)([a-z]*)$/$1$2④/
    - xform/m̄([a-z]*)$/m$1①/
    - xform/m̀([a-z]*)$/m$1④/
    - xlit/āáǎàēéěèīíǐìōóǒòūúǔùüǖǘǚǜńňǹḿ/aaaaeeeeiiiioooouuuuvvvvvnnnm/
    - xlit/①②③④/7890
    - xform/^ng(\d)/eng$1/
    - xform/^n(\d)/en$1/
    - xform/^m(\d)/me$1/
    - derive/^([jqxy])u(\d)$/$1v$2/
    - derive/^([aoe])([ioun])(\d)$/$1$1$2$3/
    - xform/^([aoe])(ng)?(\d)$/$1$1$2$3/
    - xform/iu(\d)$/Ⓠ$1/
    - xform/(.)ei(\d)$/$1Ⓦ$2/
    - xform/uan(\d)$/Ⓡ$1/
    - xform/[uv]e(\d)$/Ⓣ$1/
    - xform/un(\d)$/Ⓨ$1/
    - xform/^sh/Ⓤ/
    - xform/^ch/Ⓘ/
    - xform/^zh/Ⓥ/
    - xform/uo(\d)$/Ⓞ$1/
    - xform/ie(\d)$/Ⓟ$1/
    - xform/(.)i?ong(\d)$/$1Ⓢ$2/
    - xform/(ing|uai)(\d)$/Ⓚ$2/
    - xform/(.)ai(\d)$/$1Ⓓ$2/
    - xform/(.)eng(\d)$/$1Ⓖ$2/
    - xform/(.)en(\d)$/$1Ⓕ$2/
    - xform/[iu]ang(\d)$/Ⓛ$1/
    - xform/(.)ang(\d)$/$1Ⓗ$2/
    - xform/ian(\d)$/Ⓜ$1/
    - xform/(.)an(\d)$/$1Ⓙ$2/
    - xform/(.)ou(\d)$/$1Ⓩ$2/
    - xform/[iu]a(\d)$/Ⓧ$1/
    - xform/iao(\d)$/Ⓝ$1/
    - xform/(.)ao(\d)$/$1Ⓒ$2/
    - xform/ui(\d)$/Ⓥ$1/
    - xform/in(\d)$/Ⓑ$1/
    - xlit/ⓆⓌⓇⓉⓎⓊⒾⓄⓅⓈⒹⒻⒼⒽⒿⓀⓁⓏⓍⒸⓋⒷⓃⓂ/qwrtyuiopsdfghjklzxcvbnm/
    - derive/^(..)(\d)$/$1/
translator:
  dictionary: wx_toned
  prism: wx_flypy
  enable_user_dict: false
)YAML");

  hamster::set_fuzzy_pinyin_mask(
      hamster::kFuzzy_ZH_to_Z | hamster::kFuzzy_F_to_H |
      hamster::kFuzzy_H_to_F | hamster::kFuzzy_ENG_to_EN |
      hamster::kFuzzy_IANG_to_IAN);

  {
    const char* kDeployModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kDeployModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  // Verify fuzzy rules were inserted at index 10 (right after
  // `xlit/①②③④/7890`).
  rime::Config wx_built;
  ASSERT_TRUE(
      wx_built.LoadFromFile(sandbox.staging_dir() / "wx_full.schema.yaml"));
  auto wx_alg = wx_built.GetList("speller/algebra");
  ASSERT_NE(wx_alg, nullptr);
  ASSERT_GT(wx_alg->size(), 12u);
  EXPECT_EQ(wx_alg->GetValueAt(9)->str(), "xlit/①②③④/7890");
  EXPECT_EQ(wx_alg->GetValueAt(10)->str(), "derive/^zh/@z/");

  hamster::clear_fuzzy_pinyin_override();
  {
    const char* kRuntimeOnlyModules[] = {"default", nullptr};
    ScopedRimeInstance keyboard_rime(sandbox, kRuntimeOnlyModules);
    auto* api = rime_get_api();
    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);

    // 1. Wanxiang Full Pinyin: toned finals & f<->h work (plus tone digit
    // 7/0!).
    ASSERT_TRUE(api->select_schema(session, "wx_full"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zang"), "张"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zang7"), "张"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fen"), "风"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "heng"), "风"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fei"), "灰"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fa"), "花"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fan"), "汉"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "han"), "饭"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "lian"), "良"));

    // 2. Wanxiang Flypy Double Pinyin:
    ASSERT_TRUE(api->select_schema(session, "wx_flypy"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zh"), "张"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "ff"), "风"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fw"), "灰"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fa"), "花"));
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "fx"), "花"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fj"), "汉"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "hj"), "饭"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "lm"), "良"));

    api->destroy_session(session);
  }
}

TEST(FuzzyDeployIntegrationTest,
     UnconfiguredMaintenancePreservesExistingFuzzyAndExplicitZeroClears) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("unconfigured_guard");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_pinyin
)YAML");
  WriteStandardMandarinBaseDict(sandbox.user_dir());
  WriteFullPinyinSchema(sandbox.user_dir());

  // Step 1: Host explicitly deploys with `ZH_to_Z | N_to_L`.
  hamster::set_fuzzy_pinyin_mask(hamster::kFuzzy_ZH_to_Z |
                                 hamster::kFuzzy_N_to_L);
  {
    const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance rime1(sandbox, kModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  // Step 2: Simulate a fresh process running `deploy()` WITHOUT calling
  // `set_fuzzy_pinyin_mask` (even when `.custom.yaml` was modified!).
  hamster::clear_fuzzy_pinyin_override();
  WriteTextFile(sandbox.user_dir() / "test_pinyin.custom.yaml",
                "patch:\n  menu/page_size: 7\n");
  {
    const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance rime2(sandbox, kModules);
    auto* api = rime_get_api();
    ASSERT_TRUE(api->deploy());

    rime::Config built;
    ASSERT_TRUE(
        built.LoadFromFile(sandbox.staging_dir() / "test_pinyin.schema.yaml"));
    int page_size = 0;
    EXPECT_TRUE(built.GetInt("menu/page_size", &page_size));
    EXPECT_EQ(page_size, 7);

    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zang"), "张"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "lan"), "南"));
    api->destroy_session(session);
  }

  // Step 3: Explicit `set_fuzzy_pinyin_mask(0)` cleanly clears fuzzy rules.
  hamster::set_fuzzy_pinyin_mask(0);
  {
    const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance rime3(sandbox, kModules);
    auto* api = rime_get_api();
    ASSERT_TRUE(api->deploy());

    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "zang"), "张"));
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "lan"), "南"));
    api->destroy_session(session);
  }
}

TEST(FuzzyDeployIntegrationTest,
     OverridesReadOnlyPrebuiltDataDirFallbackIntoStagingDir) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("prebuilt_fallback");

  WriteTextFile(sandbox.shared_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_pinyin
)YAML");
  WriteStandardMandarinBaseDict(sandbox.shared_dir());
  WriteFullPinyinSchema(sandbox.shared_dir());

  // Pre-populate `shared/build` (`prebuilt_data_dir`) with an up-to-date
  // non-fuzzy build, then wipe `user/build` (`staging_dir`).
  hamster::set_fuzzy_pinyin_mask(0);
  {
    const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance prebuilder(sandbox, kModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }
  const fs::path prebuilt_dir = sandbox.shared_dir() / "build";
  fs::create_directories(prebuilt_dir);
  for (const auto& entry : fs::directory_iterator(sandbox.staging_dir())) {
    fs::copy_file(entry.path(), prebuilt_dir / entry.path().filename(),
                  fs::copy_options::overwrite_existing);
  }
  fs::remove_all(sandbox.staging_dir());
  const std::string original_prebuilt_schema =
      ReadTextFile(prebuilt_dir / "test_pinyin.schema.yaml");

  // Enable fuzzy pinyin without touching any source YAML timestamps.
  hamster::set_fuzzy_pinyin_mask(hamster::kFuzzy_ZH_to_Z);
  {
    const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kModules);
    auto* api = rime_get_api();
    ASSERT_TRUE(api->deploy());

    EXPECT_TRUE(fs::exists(sandbox.staging_dir() / "test_pinyin.schema.yaml"));
    EXPECT_TRUE(fs::exists(sandbox.staging_dir() / "test_pinyin.prism.bin"));
    EXPECT_EQ(ReadTextFile(prebuilt_dir / "test_pinyin.schema.yaml"),
              original_prebuilt_schema);

    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zang"), "张"));
    api->destroy_session(session);
  }
}

TEST(FuzzyDeployIntegrationTest,
     PreventsTransitiveInitialChainingAndPalatalPollution) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("no_chaining");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_pinyin
  - schema: test_flypy
)YAML");
  WriteStandardMandarinBaseDict(sandbox.user_dir());
  WriteFullPinyinSchema(sandbox.user_dir());
  WriteFlypySchemaSharingDict(sandbox.user_dir());

  // Enable BOTH `N <-> L` and `R <-> L` simultaneously (plus `F <-> H`).
  hamster::set_fuzzy_pinyin_mask(
      hamster::kFuzzy_N_to_L | hamster::kFuzzy_L_to_N | hamster::kFuzzy_R_to_L |
      hamster::kFuzzy_L_to_R | hamster::kFuzzy_F_to_H | hamster::kFuzzy_H_to_F);
  {
    const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  hamster::clear_fuzzy_pinyin_override();
  {
    const char* kRuntimeOnlyModules[] = {"default", nullptr};
    ScopedRimeInstance keyboard_rime(sandbox, kRuntimeOnlyModules);
    auto* api = rime_get_api();
    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);

    ASSERT_TRUE(api->select_schema(session, "test_pinyin"));
    // Direct pairs work:
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "lan"), "南"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "ran"), "兰"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "ri"), "里"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "li"), "日"));
    // Same-final & labial-velar f<->h both work:
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "ha"), "发"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "hua"), "发"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "heng"), "风"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "hong"), "风"));
    // Transitive `N -> L -> R` MUST NOT happen (`ran` must NOT match "南"):
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "ran"), "南"));
    // Palatal `lian` MUST NOT become `rian`:
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "rian"), "连"));

    // Double-pinyin empty slot `rm` (`r` + `ian`) MUST NOT match "连":
    ASSERT_TRUE(api->select_schema(session, "test_flypy"));
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "rm"), "连"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "rj"), "兰"));
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "rj"), "南"));

    api->destroy_session(session);
  }
}

TEST(FuzzyDeployIntegrationTest,
     FirstDeployScansPastLongSingleLetterRunAndSupportsLuaSmartSection) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("large_a_and_lua_smart");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: test_moran_like
)YAML");

  // Dictionary starting with 80 single-letter `a`/`ā` homophones before any
  // multi-letter syllables appear.
  std::ostringstream dict_ss;
  dict_ss << "---\nname: big_a_dict\nversion: \"1.0\"\n...\n";
  for (int i = 0; i < 80; ++i) {
    dict_ss << "阿\tā\t" << (100 - i) << "\n";
  }
  dict_ss << "张\tzhang\t100\n南\tnan\t100\n";
  WriteTextFile(sandbox.user_dir() / "big_a_dict.dict.yaml", dict_ss.str());

  // Schema whose primary script dictionary lives under `smart/dictionary`
  // driven by `lua_translator`, alongside a `table_translator@fixed`.
  WriteTextFile(
      sandbox.user_dir() / "fixed_table.dict.yaml",
      "---\nname: fixed_table\nversion: \"1.0\"\n...\n工\taaaa\t100\n");
  WriteTextFile(sandbox.user_dir() / "test_moran_like.schema.yaml",
                R"YAML(schema:
  schema_id: test_moran_like
  name: 类魔然双节测试
engine:
  processors: [speller, selector, express_editor]
  segmentors: [abc_segmentor, fallback_segmentor]
  translators:
    - table_translator@fixed
    - lua_translator@*dummy_express
speller:
  alphabet: zyxwvutsrqponmlkjihgfedcba
  algebra:
    - xlit/āáǎà/aaaa/
smart:
  dictionary: big_a_dict
  spelling_hints: 5
  enable_user_dict: false
fixed:
  dictionary: fixed_table
  enable_sentence: false
  enable_user_dict: false
)YAML");

  hamster::set_fuzzy_pinyin_mask(hamster::kFuzzy_ZH_to_Z);
  {
    const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  rime::Config built;
  ASSERT_TRUE(built.LoadFromFile(sandbox.staging_dir() /
                                 "test_moran_like.schema.yaml"));
  EXPECT_GT(built.GetListSize("speller/algebra"), 1u);
  rime::string isolated_prism;
  EXPECT_TRUE(built.GetString("smart/prism", &isolated_prism));
  EXPECT_EQ(isolated_prism, "test_moran_like");
}

TEST(FuzzyDeployIntegrationTest,
     SupportsDirectTonedDoublePinyinAndPreservesSentinelStripWhenPreexisting) {
  ScopedFuzzyMaskReset reset;
  ScopedTempDir sandbox("direct_toned_dp");

  WriteTextFile(sandbox.user_dir() / "default.yaml",
                R"YAML(config_version: "1.0"
schema_list:
  - schema: wx_direct_dp
)YAML");
  WriteTextFile(sandbox.user_dir() / "wx_direct_dp.dict.yaml",
                R"YAML(---
name: wx_direct_dp
version: "1.0"
sort: by_weight
...
张	zhāng	100
风	fēng	100
灰	huī	100
花	huā	100
饭	fàn	100
汉	hàn	100
良	liáng	100
略	luè	100
)YAML");
  // Direct-toned double-pinyin (modeled after `万象双拼`, without a
  // tone-stripping `xlit`), plus a pre-existing trailing `xform/^@//` rule in
  // the user's schema to verify injected stage sentinel strips are never
  // dropped by deduplication.
  WriteTextFile(sandbox.user_dir() / "wx_direct_dp.schema.yaml",
                R"YAML(schema:
  schema_id: wx_direct_dp
  name: 带调直映双拼测试
engine:
  processors: [speller, selector, express_editor]
  segmentors: [abc_segmentor, fallback_segmentor]
  translators: [script_translator]
speller:
  alphabet: zyxwvutsrqponmlkjihgfedcba
  delimiter: " '"
  algebra:
    - xform/Ⅹ//
    - xform/^zh/V/
    - xform/^(.)(āng)$/$1K/
    - xform/^(.)(ān)$/$1P/
    - xform/^(.)(àn)$/$1J/
    - xform/^(.)(ēng)$/$1C/
    - xform/^(.)(ēn)$/$1B/
    - xform/^(.)(ēi)$/$1W/
    - xform/^(.)(uī)$/$1V/
    - xform/^(.)(uā)$/$1Y/
    - xform/^(.)(ā)$/$1A/
    - xform/^(.)(iáng)$/$1I/
    - xform/^(.)(ián)$/$1X/
    - xform/^(.)(uè)$/$1T/
    - xlit/ABCDEFGHIJKLMNOPQRSTUVWXYZ/abcdefghijklmnopqrstuvwxyz/
    - xform/^@//
translator:
  dictionary: wx_direct_dp
  enable_user_dict: false
)YAML");

  hamster::set_fuzzy_pinyin_mask(
      hamster::kFuzzy_ZH_to_Z | hamster::kFuzzy_F_to_H |
      hamster::kFuzzy_H_to_F | hamster::kFuzzy_ANG_to_AN |
      hamster::kFuzzy_ENG_to_EN | hamster::kFuzzy_IANG_to_IAN |
      hamster::kFuzzy_L_to_R);
  {
    const char* kModules[] = {"default", "deployer", "fuzzy", nullptr};
    ScopedRimeInstance app_rime(sandbox, kModules);
    ASSERT_TRUE(rime_get_api()->deploy());
  }

  hamster::clear_fuzzy_pinyin_override();
  {
    const char* kRuntimeOnlyModules[] = {"default", nullptr};
    ScopedRimeInstance keyboard_rime(sandbox, kRuntimeOnlyModules);
    auto* api = rime_get_api();
    RimeSessionId session = api->create_session();
    ASSERT_NE(session, 0u);
    ASSERT_TRUE(api->select_schema(session, "wx_direct_dp"));

    // `zhāng` (vk): `zh->z` => `zk`; `ang->an` => `vp`; both => `zp`!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zk"), "张"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "vp"), "张"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "zp"), "张"));
    // `fēng` (fc): `eng->en` (`fēn`) => `fb`, `f->h` (`hēng`) => `hc`!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fb"), "风"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "hc"), "风"));
    // `huī` (hv): `h->f` (`fēi`) => `fw`; `huā` (hy): `h->f` (`fā`) => `fa`!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fw"), "灰"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fa"), "花"));
    // `fàn` (fj) <-> `hàn` (hj) same-final direct-toned UTF-8!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "hj"), "饭"));
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "fj"), "汉"));
    // `liáng` (li): `iang->ian` (`lián`) => `lx`!
    EXPECT_TRUE(ContainsCandidate(QueryCandidates(session, "lx"), "良"));
    // `luè` (lt): `L_to_R` must NOT falsely match UTF-8 `è` after `u` (`rt`
    // must NOT match "略")!
    EXPECT_FALSE(ContainsCandidate(QueryCandidates(session, "rt"), "略"));

    api->destroy_session(session);
  }
}

}  // namespace

int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  RIME_STRUCT(RimeTraits, traits);
  traits.app_name = "rime.fuzzy.unit";
  rime_get_api()->setup(&traits);
  return RUN_ALL_TESTS();
}
