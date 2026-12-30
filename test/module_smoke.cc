// Copyright RIME Developers. Distributed under the BSD License.

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include <rime/service.h>
#include <rime_api.h>

#include "fuzzy_deploy_api.h"

namespace fs = std::filesystem;

namespace {

void WriteFile(const fs::path& path, const char* text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path.c_str(), std::ios::binary | std::ios::trunc);
  out << text;
}

}  // namespace

int main() {
  const auto stamp =
      std::chrono::steady_clock::now().time_since_epoch().count();
  const fs::path root =
      fs::temp_directory_path() / ("rime_fuzzy_smoke_" + std::to_string(stamp));
  const fs::path shared_dir = root / "shared";
  const fs::path user_dir = root / "user";
  const fs::path prebuilt_dir = shared_dir / "build";
  const fs::path staging_dir = user_dir / "build";
  fs::create_directories(shared_dir);
  fs::create_directories(user_dir);

  WriteFile(user_dir / "default.yaml",
            "config_version: \"1.0\"\n"
            "schema_list:\n"
            "  - schema: smoke_pinyin\n");
  WriteFile(user_dir / "smoke_pinyin.dict.yaml",
            "---\n"
            "name: smoke_pinyin\n"
            "version: \"1.0\"\n"
            "...\n"
            "张\tzhang\t100\n"
            "脏\tzang\t80\n"
            "南\tnan\t100\n");
  WriteFile(user_dir / "smoke_pinyin.schema.yaml",
            "schema:\n"
            "  schema_id: smoke_pinyin\n"
            "  name: Smoke Pinyin\n"
            "engine:\n"
            "  processors: [speller, selector, express_editor]\n"
            "  segmentors: [abc_segmentor, fallback_segmentor]\n"
            "  translators: [script_translator]\n"
            "speller:\n"
            "  alphabet: zyxwvutsrqponmlkjihgfedcba\n"
            "  algebra:\n"
            "    - erase/^xx$/\n"
            "translator:\n"
            "  dictionary: smoke_pinyin\n"
            "  enable_user_dict: false\n");

  const std::string shared_s = shared_dir.string();
  const std::string user_s = user_dir.string();
  const std::string prebuilt_s = prebuilt_dir.string();
  const std::string staging_s = staging_dir.string();

  RIME_STRUCT(RimeTraits, traits);
  traits.shared_data_dir = shared_s.c_str();
  traits.user_data_dir = user_s.c_str();
  traits.prebuilt_data_dir = prebuilt_s.c_str();
  traits.staging_dir = staging_s.c_str();
  traits.app_name = "rime.fuzzy.smoke";

  auto* api = rime_get_api();
  api->setup(&traits);
  api->initialize(&traits);

  bool ok = true;
  RimeModule* mod = api->find_module("fuzzy");
  if (!mod || !mod->get_api) {
    std::cerr << "missing 'fuzzy' module or custom get_api\n";
    ok = false;
  } else {
    auto* fuzzy_api = reinterpret_cast<RimeFuzzyDeployApi*>(mod->get_api());
    if (!fuzzy_api || !RIME_PROVIDED(fuzzy_api, set_fuzzy_pinyin_mask) ||
        !RIME_PROVIDED(fuzzy_api, get_fuzzy_pinyin_mask) ||
        !RIME_PROVIDED(fuzzy_api, clear_fuzzy_pinyin_override)) {
      std::cerr << "invalid RimeFuzzyDeployApi table\n";
      ok = false;
    } else {
      fuzzy_api->set_fuzzy_pinyin_mask(kRimeFuzzy_ZH_to_Z | kRimeFuzzy_N_to_L,
                                       True);
      Bool penalize = False;
      const uint32_t roundtrip = fuzzy_api->get_fuzzy_pinyin_mask(&penalize);
      ok &= (roundtrip == (kRimeFuzzy_ZH_to_Z | kRimeFuzzy_N_to_L));
      ok &= (penalize == True);

      // End-to-end deployment + query through module API alone
      api->start_maintenance(True);
      api->join_maintenance_thread();

      RimeSessionId session = api->create_session();
      ok &= (session != 0);
      if (session != 0) {
        api->simulate_key_sequence(session, "zang");
        bool matched_zhang = false;
        RimeCandidateListIterator iter{};
        if (api->candidate_list_begin(session, &iter)) {
          while (api->candidate_list_next(&iter)) {
            if (iter.candidate.text &&
                std::strcmp(iter.candidate.text, "张") == 0) {
              matched_zhang = true;
            }
          }
          api->candidate_list_end(&iter);
        }
        ok &= matched_zhang;
        api->destroy_session(session);
      }

      fuzzy_api->clear_fuzzy_pinyin_override();
    }
  }

  auto& before_notifier =
      rime::Service::instance().deployer().before_schema_deploy();
  auto& after_notifier =
      rime::Service::instance().deployer().after_schema_deploy();
  ok &= !before_notifier.empty();
  ok &= !after_notifier.empty();

  api->finalize();
  ok &= before_notifier.empty();
  ok &= after_notifier.empty();

  std::error_code ec;
  fs::remove_all(root, ec);

  std::cout << (ok ? "fuzzy module PASS\n" : "fuzzy module FAIL\n");
  return ok ? 0 : 1;
}
