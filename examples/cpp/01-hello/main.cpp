/*
 * 01 - Hello, plugin (C++)
 *
 * The same plugin as c/01-hello, written in C++.
 *
 * Build with wasi-sdk 34:
 *   wasm32-wasip3-clang++ -Oz -std=c++23 -fbracket-depth=1024 -fno-exceptions \
 *       -I$PUMPKIN_API_DIR/include \
 *       $PUMPKIN_API_DIR/lib/libpumpkin-api-cpp.a main.cpp \
 *       -o hello-cpp.wasm -mexec-model=reactor
 */
#include "pumpkin_api.hpp"

namespace api = pumpkin::plugin;

/* 1. Describe the plugin. Shown by "/plugin list" in game. */
pumpkin::Metadata get_metadata() {
  static constexpr std::string_view authors[] = {"Your Name"};
  return {
      .name = "hello-cpp",
      .version = "0.1.0",
      .authors = authors,
      .description = "My first Pumpkin plugin, written in C++.",
  };
}

/* 2. Called once when the server loads the plugin. */
wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  (void)context; /* we do not need the context in this example */
  api::logging::Log(api::logging::Level::kInfo, "[hello-cpp] loaded!");
  co_return {};
}

/* 3. Called once when the plugin is unloaded or the server stops. */
wit::Task<std::expected<void, wit::string>> on_unload(api::context::Context context) {
  (void)context;
  api::logging::Log(api::logging::Level::kInfo, "[hello-cpp] unloaded, goodbye!");
  co_return {};
}

/* 4. Hand our functions to the generated glue code. */
REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_unload = on_unload,
})
