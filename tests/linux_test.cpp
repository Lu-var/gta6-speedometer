#include <dlfcn.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "pengvin_mod.h"

namespace {

#define CHECK(x) \
  do { \
    if (!(x)) { \
      std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #x); \
      std::exit(1); \
    } \
  } while (false)

void logMessage(std::uintptr_t, pengvin_log_level_t, pengvin_utf8_t) {}

pengvin_config_id_t registerBool(std::uintptr_t, pengvin_utf8_t, pengvin_utf8_t, pengvin_utf8_t, bool,
                                 pengvin_config_bool_fn, std::uintptr_t) { return 1; }
pengvin_config_id_t registerInt(std::uintptr_t, pengvin_utf8_t, pengvin_utf8_t, pengvin_utf8_t,
                                std::int64_t, std::int64_t, std::int64_t, std::int64_t,
                                pengvin_config_int_fn, std::uintptr_t) { return 1; }
pengvin_config_id_t registerChoice(std::uintptr_t, pengvin_utf8_t, pengvin_utf8_t, pengvin_utf8_t,
                                   const pengvin_utf8_t*, std::size_t, std::uint32_t,
                                   pengvin_config_choice_fn, std::uintptr_t) { return 1; }
std::uint32_t installDetour(std::uintptr_t, const pengvin_detour_desc_t*, std::uint64_t*) {
  return PENGVIN_HOOK_INVALID;
}
std::uint32_t removeDetour(std::uintptr_t, std::uint64_t) { return PENGVIN_HOOK_NOT_FOUND; }

pengvin_host_api_t hostApi() {
  static std::array<std::byte, 0x400> invalidTitle{};
  pengvin_host_api_t host{};
  host.abi_version = PENGVIN_MOD_ABI_VERSION;
  host.size = sizeof(host);
  host.title_base = reinterpret_cast<std::uintptr_t>(invalidTitle.data());
  host.title_image_size = 0x400;
  host.log = logMessage;
  host.config.register_bool = registerBool;
  host.config.register_int = registerInt;
  host.config.register_choice = registerChoice;
  host.detours.install = installDetour;
  host.detours.remove = removeDetour;
  return host;
}

}  // namespace

int main(int argc, char** argv) {
  CHECK(argc == 2);
  void* library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!library) std::fprintf(stderr, "%s\n", dlerror());
  CHECK(library);
  const auto entry = reinterpret_cast<bool (*)(const pengvin_host_api_t*, pengvin_mod_callbacks_t*)>(
      dlsym(library, PENGVIN_MOD_ENTRY_SYMBOL));
  CHECK(entry);

  pengvin_mod_callbacks_t callbacks{};
  callbacks.size = sizeof(callbacks);
  CHECK(!entry(nullptr, &callbacks));
  pengvin_host_api_t host = hostApi();
  CHECK(!entry(&host, &callbacks));
  host.abi_version = 2;
  CHECK(!entry(&host, &callbacks));
  std::puts("ok: shared library exports the PengVIn entry and rejects invalid hosts");
  dlclose(library);
}
