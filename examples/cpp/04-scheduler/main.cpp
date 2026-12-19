/*
 * 04 - Run code on a timer (C++)
 *
 * Broadcasts a message every 60 seconds, starting 10 seconds after load.
 * Minecraft runs 20 game ticks per second, so:
 *   200 ticks  = 10 seconds (first run)
 *   1200 ticks = 60 seconds (every run after that)
 *
 * Shows:
 *   - scheduling a repeating task in on_load
 *   - cancelling it in on_unload
 *   - doing async work (BroadcastMessage) inside a task
 *
 * Build with wasi-sdk 34:
 *   wasm32-wasip3-clang++ -Oz -std=c++23 -fbracket-depth=1024 -fno-exceptions \
 *       -I$PUMPKIN_API_DIR/include \
 *       $PUMPKIN_API_DIR/lib/libpumpkin-api-cpp.a main.cpp \
 *       -o scheduler-cpp.wasm -mexec-model=reactor
 */
#include "pumpkin_api.hpp"

namespace api = pumpkin::plugin;

static uint32_t g_announce_task = 0;

static wit::Task<void> announce(api::server::Server server) {
  co_await server.BroadcastMessage(
      api::text::TextComponent::Text("This server runs Pumpkin plugins!"),
      api::text::TextComponent::Text("[Announcement]"));
  co_return;
}

pumpkin::Metadata get_metadata() {
  return {
      .name = "announce-cpp",
      .version = "0.1.0",
      .description = "Example: a repeating announcement task (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  (void)context;
  g_announce_task = pumpkin::schedule_repeating_task(announce, 200, 1200);
  co_return {};
}

wit::Task<std::expected<void, wit::string>> on_unload(api::context::Context context) {
  (void)context;
  if (g_announce_task != 0) {
    pumpkin::cancel_task(g_announce_task);
    g_announce_task = 0;
  }
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_unload = on_unload,
})
