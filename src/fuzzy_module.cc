// Copyright RIME Developers. Distributed under the BSD License.

#if !defined(_WIN32)
#include <dlfcn.h>
#endif

#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>

#include <boost/algorithm/string/predicate.hpp>

#include <rime/common.h>
#include <rime/config.h>
#include <rime/config/config_compiler.h>
#include <rime/config/config_cow_ref.h>
#include <rime/config/plugins.h>
#include <rime/deployer.h>
#include <rime/module.h>
#include <rime/registry.h>
#include <rime/resource.h>
#include <rime/service.h>
#include <rime_api.h>

#include "fuzzy_deploy_api.h"
#include "fuzzy_rules.h"

namespace {

constexpr uint64_t kDefaultPenalizeBit = uint64_t{1} << 32;
constexpr uint64_t kConfiguredBit = uint64_t{1} << 33;

// Bit 33: host explicitly called `set_fuzzy_pinyin_mask` (0 = unconfigured
// pass-through so incidental maintenance tasks never wipe previously deployed
// fuzzy builds); Bit 32: penalize_fuzzy (default 1 = true); Bits 0..31: mask.
std::atomic<uint64_t> g_fuzzy_state{kDefaultPenalizeBit};

std::mutex g_live_cache_mutex;
// Keeps invalidated `Config` handles alive across `OnBeforeSchemaDeploy` ->
// `ConfigFileUpdate::Run` so `ConfigComponentBase`'s `weak_ptr<ConfigData>`
// cache does not expire and reload stale `prebuilt_data_dir` artifacts.
std::map<std::string, rime::an<rime::Config>> g_pinned_invalidated_configs;

void ReadFuzzyState(uint32_t* out_mask,
                    bool* out_penalize,
                    bool* out_configured = nullptr) {
  const uint64_t packed = g_fuzzy_state.load(std::memory_order_relaxed);
  *out_mask =
      static_cast<uint32_t>(packed & 0xFFFFFFFFu) & kRimeFuzzy_AllValidMask;
  *out_penalize = ((packed >> 32) & 1u) != 0;
  if (out_configured) {
    *out_configured = ((packed >> 33) & 1u) != 0;
  }
}

std::string MakeFuzzySignature(uint32_t mask, bool penalize) {
  if (mask == 0) {
    return "0";
  }
  return std::to_string(mask) + (penalize ? ":fuzz" : ":derive");
}

bool ParseFuzzySignature(const std::string& sig,
                         uint32_t* out_mask,
                         bool* out_penalize) {
  if (sig.empty() || sig == "0") {
    *out_mask = 0;
    *out_penalize = true;
    return true;
  }
  const size_t colon = sig.find(':');
  if (colon == std::string::npos || colon == 0) {
    return false;
  }
  const std::string mode = sig.substr(colon + 1);
  if (mode != "fuzz" && mode != "derive") {
    return false;
  }
  char* end_ptr = nullptr;
  const unsigned long parsed = std::strtoul(sig.c_str(), &end_ptr, 10);
  if (end_ptr != sig.c_str() + colon) {
    return false;
  }
  *out_mask = static_cast<uint32_t>(parsed) & kRimeFuzzy_AllValidMask;
  *out_penalize = (mode == "fuzz");
  return true;
}

bool IsSignatureMatch(uint32_t mask,
                      const std::string& expected_sig,
                      const std::string& actual_sig) {
  if (mask == 0) {
    return actual_sig.empty() || actual_sig == "0";
  }
  return actual_sig == expected_sig;
}

void PinInvalidatedConfig(const std::string& resource_id,
                          rime::an<rime::Config> config) {
  std::lock_guard<std::mutex> lock(g_live_cache_mutex);
  g_pinned_invalidated_configs[resource_id] = std::move(config);
}

rime::an<rime::Config> ConsumePinnedInvalidatedConfig(
    const std::string& resource_id) {
  std::lock_guard<std::mutex> lock(g_live_cache_mutex);
  auto it = g_pinned_invalidated_configs.find(resource_id);
  if (it == g_pinned_invalidated_configs.end()) {
    return nullptr;
  }
  rime::an<rime::Config> cfg = std::move(it->second);
  g_pinned_invalidated_configs.erase(it);
  return cfg;
}

void ClearLiveCachedResources() {
  std::lock_guard<std::mutex> lock(g_live_cache_mutex);
  g_pinned_invalidated_configs.clear();
}

void OnBeforeSchemaDeploy(rime::Deployer* deployer,
                          const rime::string& schema_id) {
  if (!deployer || schema_id.empty()) {
    return;
  }
  try {
    uint32_t mask = 0;
    bool penalize = true;
    bool configured = false;
    ReadFuzzyState(&mask, &penalize, &configured);
    if (!configured) {
      // Host has not configured fuzzy-pinyin in this process; preserve existing
      // deployed artifacts untouched.
      return;
    }
    const std::string expected_sig = MakeFuzzySignature(mask, penalize);

    const std::string file_name = schema_id + ".schema.yaml";
    const rime::path staging_path = deployer->staging_dir / file_name;
    const rime::path prebuilt_path = deployer->prebuilt_data_dir / file_name;
    std::error_code ec;
    bool disk_matched = false;
    if (std::filesystem::is_regular_file(staging_path, ec)) {
      rime::Config disk_cfg;
      if (disk_cfg.LoadFromFile(staging_path)) {
        rime::string disk_sig;
        disk_cfg.GetString("__build_info/fuzzy_sig", &disk_sig);
        disk_matched = IsSignatureMatch(mask, expected_sig, disk_sig);
      }
      if (!disk_matched) {
        std::filesystem::remove(staging_path, ec);
      }
    } else if (!prebuilt_path.empty() &&
               std::filesystem::is_regular_file(prebuilt_path, ec)) {
      rime::Config prebuilt_cfg;
      if (prebuilt_cfg.LoadFromFile(prebuilt_path)) {
        rime::string prebuilt_sig;
        prebuilt_cfg.GetString("__build_info/fuzzy_sig", &prebuilt_sig);
        disk_matched = IsSignatureMatch(mask, expected_sig, prebuilt_sig);
      }
    }

    if (!disk_matched) {
      // Invalidate `__build_info` on the `ConfigComponent` entry and keep its
      // `shared_ptr<ConfigData>` pinned until `ConfigFileUpdate` finishes. This
      // simultaneously handles:
      // 1) live in-process Sessions holding the old `ConfigData` in `weak_ptr`;
      // 2) read-only `prebuilt_data_dir/<schema>.schema.yaml` fallbacks that
      //    cannot be deleted from disk and would otherwise reload fresh
      //    timestamps if a temporary handle were destroyed before
      //    `ConfigFileUpdate`.
      if (auto* cfg_comp = rime::Config::Require("config")) {
        const std::string resource_id = schema_id + ".schema";
        rime::an<rime::Config> cached(cfg_comp->Create(resource_id));
        if (cached && !cached->IsNull("__build_info")) {
          rime::string mem_sig;
          cached->GetString("__build_info/fuzzy_sig", &mem_sig);
          if (!IsSignatureMatch(mask, expected_sig, mem_sig)) {
            cached->SetItem("__build_info", nullptr);
            PinInvalidatedConfig(resource_id, std::move(cached));
          }
        }
      }
    }
  } catch (const std::exception& ex) {
    LOG(ERROR) << "fuzzy.before_schema_deploy failed for '" << schema_id
               << "': " << ex.what();
  } catch (...) {
    LOG(ERROR) << "fuzzy.before_schema_deploy failed for '" << schema_id << "'";
  }
}

void OnAfterSchemaDeploy(rime::Deployer* /*deployer*/,
                         const rime::string& schema_id) {
  if (!schema_id.empty()) {
    ConsumePinnedInvalidatedConfig(schema_id + ".schema");
  }
}

class FuzzyConfigCompilerPlugin : public rime::ConfigCompilerPlugin {
 public:
  bool ReviewCompileOutput(
      rime::ConfigCompiler* /*compiler*/,
      rime::an<rime::ConfigResource> /*resource*/) override {
    return true;
  }

  bool ReviewLinkOutput(rime::ConfigCompiler* /*compiler*/,
                        rime::an<rime::ConfigResource> resource) override {
    if (!resource || !resource->loaded ||
        !boost::ends_with(resource->resource_id, ".schema")) {
      return true;
    }

    uint32_t mask = 0;
    bool penalize = true;
    bool configured = false;
    ReadFuzzyState(&mask, &penalize, &configured);
    if (!configured) {
      // Inherit previously deployed `fuzzy_sig` if this schema is being rebuilt
      // due to an unrelated YAML edit (e.g. `.custom.yaml` change) while the
      // host has not configured fuzzy-pinyin in this process.
      rime::the<rime::ResourceResolver> deployed_resolver(
          rime::Service::instance().CreateDeployedResourceResolver(
              {"compiled_config", "", ".yaml"}));
      if (deployed_resolver) {
        const rime::path prev_path =
            deployed_resolver->ResolvePath(resource->resource_id);
        std::error_code ec;
        if (!prev_path.empty() &&
            std::filesystem::is_regular_file(prev_path, ec)) {
          rime::Config prev_cfg;
          rime::string prev_sig;
          if (prev_cfg.LoadFromFile(prev_path) &&
              prev_cfg.GetString("__build_info/fuzzy_sig", &prev_sig)) {
            ParseFuzzySignature(prev_sig, &mask, &penalize);
          }
        }
      }
    }
    const std::string sig = MakeFuzzySignature(mask, penalize);

    *rime::Cow(rime::Cow(resource, "__build_info"), "fuzzy_sig") =
        rime::New<rime::ConfigValue>(sig);

    if (mask == 0) {
      return true;
    }

    std::string dict_name;
    std::string translator_ns;
    if (!rime::fuzzy::IsMandarinPinyinSchema(resource, &dict_name,
                                             &translator_ns)) {
      return true;
    }

    const auto rules = rime::fuzzy::BuildFuzzyAlgebraRules(mask, penalize);
    if (rules.empty()) {
      return true;
    }

    auto root = rime::As<rime::ConfigMap>(**resource);
    auto speller =
        root ? rime::As<rime::ConfigMap>(root->Get("speller")) : nullptr;
    auto algebra =
        speller ? rime::As<rime::ConfigList>(speller->Get("algebra")) : nullptr;
    if (!algebra) {
      return true;
    }

    std::set<std::string> existing;
    for (size_t i = 0; i < algebra->size(); ++i) {
      if (auto v = algebra->GetValueAt(i)) {
        existing.insert(v->str());
      }
    }

    const size_t insert_pos = rime::fuzzy::FindAlgebraInsertPosition(algebra);
    auto merged = rime::New<rime::ConfigList>();
    for (size_t i = 0; i < insert_pos; ++i) {
      merged->Append(algebra->GetAt(i));
    }
    for (const auto& rule : rules) {
      if (existing.find(rule) == existing.end()) {
        merged->Append(rime::New<rime::ConfigValue>(rule));
      }
    }
    for (size_t i = insert_pos; i < algebra->size(); ++i) {
      merged->Append(algebra->GetAt(i));
    }
    *rime::Cow(rime::Cow(resource, "speller"), "algebra") = merged;

    // Isolate prism file name when a secondary schema shares a dictionary
    // without explicitly specifying `<translator_ns>/prism`.
    constexpr size_t kSchemaSuffixLen = 7;  // ".schema"
    const std::string schema_id = resource->resource_id.substr(
        0, resource->resource_id.size() - kSchemaSuffixLen);
    if (translator_ns.empty()) {
      translator_ns = "translator";
    }
    auto translator = rime::As<rime::ConfigMap>(root->Get(translator_ns));
    auto prism_val = translator ? translator->GetValue("prism") : nullptr;
    if ((!prism_val || prism_val->str().empty()) && !schema_id.empty() &&
        !dict_name.empty() && schema_id != dict_name) {
      *rime::Cow(rime::Cow(resource, translator_ns), "prism") =
          rime::New<rime::ConfigValue>(schema_id);
    }

    return true;
  }
};

// Runs right after SaveOutputPlugin to refresh any in-memory ConfigData still
// pinned by an open Session (or invalidated prebuilt fallback) during
// same-process deployment.
class SyncLiveConfigCachePlugin : public rime::ConfigCompilerPlugin {
 public:
  SyncLiveConfigCachePlugin()
      : resolver_(rime::Service::instance().CreateStagingResourceResolver(
            {"compiled_config", "", ".yaml"})) {}

  bool ReviewCompileOutput(
      rime::ConfigCompiler* /*compiler*/,
      rime::an<rime::ConfigResource> /*resource*/) override {
    return true;
  }

  bool ReviewLinkOutput(rime::ConfigCompiler* /*compiler*/,
                        rime::an<rime::ConfigResource> resource) override {
    if (!resource) {
      return true;
    }
    rime::an<rime::Config> pinned =
        ConsumePinnedInvalidatedConfig(resource->resource_id);
    if (!pinned) {
      return true;
    }
    if (resolver_) {
      const rime::path staging_file =
          resolver_->ResolvePath(resource->resource_id);
      std::error_code ec;
      if (!staging_file.empty() &&
          std::filesystem::is_regular_file(staging_file, ec)) {
        pinned->LoadFromFile(staging_file);
      }
    }
    return true;
  }

 private:
  rime::the<rime::ResourceResolver> resolver_;
};

void InstallConfigBuilder(bool with_fuzzy_plugin) {
  auto* config_builder = new rime::ConfigComponent<rime::ConfigBuilder>(
      [with_fuzzy_plugin](rime::ConfigBuilder* builder) {
        builder->InstallPlugin(new rime::AutoPatchConfigPlugin);
        builder->InstallPlugin(new rime::DefaultConfigPlugin);
        builder->InstallPlugin(new rime::LegacyPresetConfigPlugin);
        builder->InstallPlugin(new rime::LegacyDictionaryConfigPlugin);
        if (with_fuzzy_plugin) {
          builder->InstallPlugin(new FuzzyConfigCompilerPlugin);
        }
        builder->InstallPlugin(new rime::BuildInfoPlugin);
        builder->InstallPlugin(new rime::SaveOutputPlugin);
        if (with_fuzzy_plugin) {
          builder->InstallPlugin(new SyncLiveConfigCachePlugin);
        }
      });
  rime::Registry::instance().Register("config_builder", config_builder);
}

RimeCustomApi* rime_fuzzy_get_api() {
  static RimeFuzzyDeployApi s_api = []() {
    RimeFuzzyDeployApi api{};
    RIME_STRUCT_INIT(RimeFuzzyDeployApi, api);
    api.set_fuzzy_pinyin_mask = &rime_set_fuzzy_pinyin_mask;
    api.get_fuzzy_pinyin_mask = &rime_get_fuzzy_pinyin_mask;
    api.clear_fuzzy_pinyin_override = &rime_clear_fuzzy_pinyin_override;
    return api;
  }();
  return reinterpret_cast<RimeCustomApi*>(&s_api);
}

rime::connection g_before_deploy_connection;
rime::connection g_after_deploy_connection;

}  // namespace

extern "C" {

RIME_DLL void rime_set_fuzzy_pinyin_mask(uint32_t mask, Bool penalize_fuzzy) {
  const uint32_t clean_mask =
      mask & static_cast<uint32_t>(kRimeFuzzy_AllValidMask);
  const uint64_t packed =
      kConfiguredBit | (static_cast<uint64_t>(penalize_fuzzy ? 1u : 0u) << 32) |
      clean_mask;
  g_fuzzy_state.store(packed, std::memory_order_relaxed);

  if (RimeModule* mod = rime::ModuleManager::instance().Find("fuzzy");
      mod && mod->get_api && mod->get_api != &rime_fuzzy_get_api) {
    auto* ext_api = reinterpret_cast<RimeFuzzyDeployApi*>(mod->get_api());
    if (ext_api && RIME_PROVIDED(ext_api, set_fuzzy_pinyin_mask)) {
      ext_api->set_fuzzy_pinyin_mask(clean_mask, penalize_fuzzy);
    }
  }
}

RIME_DLL uint32_t rime_get_fuzzy_pinyin_mask(Bool* out_penalize_fuzzy) {
  if (RimeModule* mod = rime::ModuleManager::instance().Find("fuzzy");
      mod && mod->get_api && mod->get_api != &rime_fuzzy_get_api) {
    auto* ext_api = reinterpret_cast<RimeFuzzyDeployApi*>(mod->get_api());
    if (ext_api && RIME_PROVIDED(ext_api, get_fuzzy_pinyin_mask)) {
      return ext_api->get_fuzzy_pinyin_mask(out_penalize_fuzzy);
    }
  }
  uint32_t mask = 0;
  bool penalize = true;
  ReadFuzzyState(&mask, &penalize);
  if (out_penalize_fuzzy) {
    *out_penalize_fuzzy = penalize ? True : False;
  }
  return mask;
}

RIME_DLL void rime_clear_fuzzy_pinyin_override(void) {
  g_fuzzy_state.store(kDefaultPenalizeBit, std::memory_order_relaxed);

  if (RimeModule* mod = rime::ModuleManager::instance().Find("fuzzy");
      mod && mod->get_api && mod->get_api != &rime_fuzzy_get_api) {
    auto* ext_api = reinterpret_cast<RimeFuzzyDeployApi*>(mod->get_api());
    if (ext_api && RIME_PROVIDED(ext_api, clear_fuzzy_pinyin_override)) {
      ext_api->clear_fuzzy_pinyin_override();
    }
  }
}

}  // extern "C"

namespace hamster {

RIME_DLL void set_fuzzy_pinyin_mask(uint32_t mask, bool penalize_fuzzy) {
  rime_set_fuzzy_pinyin_mask(mask, penalize_fuzzy ? True : False);
}

RIME_DLL uint32_t get_fuzzy_pinyin_mask(bool* out_penalize_fuzzy) {
  Bool penalize = True;
  const uint32_t mask = rime_get_fuzzy_pinyin_mask(&penalize);
  if (out_penalize_fuzzy) {
    *out_penalize_fuzzy = (penalize != False);
  }
  return mask;
}

RIME_DLL void clear_fuzzy_pinyin_override() {
  rime_clear_fuzzy_pinyin_override();
}

}  // namespace hamster

static void rime_fuzzy_initialize() {
#if defined(RIME_BUILD_SHARED_LIBS) && !defined(_WIN32)
  Dl_info dl_info{};
  if (dladdr(reinterpret_cast<const void*>(&rime_fuzzy_initialize), &dl_info) !=
          0 &&
      dl_info.dli_fname != nullptr) {
    dlopen(dl_info.dli_fname, RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE);
  }
#endif
  auto& mm = rime::ModuleManager::instance();
  if (RimeModule* core = mm.Find("core")) {
    mm.LoadModule(core);
  }

  g_before_deploy_connection.disconnect();
  g_after_deploy_connection.disconnect();
  auto& deployer = rime::Service::instance().deployer();
  g_before_deploy_connection =
      deployer.before_schema_deploy().connect(&OnBeforeSchemaDeploy);
  g_after_deploy_connection =
      deployer.after_schema_deploy().connect(&OnAfterSchemaDeploy);

  InstallConfigBuilder(/*with_fuzzy_plugin=*/true);
}

static void rime_fuzzy_finalize() {
  g_before_deploy_connection.disconnect();
  g_after_deploy_connection.disconnect();
  ClearLiveCachedResources();
  if (rime::Registry::instance().Find("config_builder") != nullptr) {
    InstallConfigBuilder(/*with_fuzzy_plugin=*/false);
  }
}

RIME_REGISTER_CUSTOM_MODULE(fuzzy) {
  module->get_api = &rime_fuzzy_get_api;
}
