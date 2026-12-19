/*
 * 03 - Listen to an event (C++)
 *
 * Every time a player joins, this plugin sends them a welcome message.
 * Shows:
 *   - registering an event handler in on_load
 *   - reading the event data (PlayerJoinEvent)
 *   - sending a message to one player
 *
 * Build with wasi-sdk 34:
 *   wasm32-wasip3-clang++ -Oz -std=c++23 -fbracket-depth=1024 -fno-exceptions \
 *       -I$PUMPKIN_API_DIR/include \
 *       $PUMPKIN_API_DIR/lib/libpumpkin-api-cpp.a main.cpp \
 *       -o events-cpp.wasm -mexec-model=reactor
 */
#include "pumpkin_api.hpp"
#include <string>

namespace api = pumpkin::plugin;

/* Runs on the game's thread every time somebody joins. Keep it quick! */
static wit::Task<void> on_player_join(api::server::Server server,
                                      const api::event::Event &event) {
  (void)server;

  /*
   * SHARP EDGE (wit-bindgen 0.64.1): the Event you are handed is not a real
   * object, so calling event.GetPlayerJoin() directly crashes or returns
   * nothing. Re-wrap it using its own address as the handle. Copy these two
   * lines into every event handler until the bindings are fixed.
   */
  const api::event::Event borrowed{wit::ResourceImportBase{
      static_cast<int32_t>(reinterpret_cast<uintptr_t>(&event))}};

  auto join = borrowed.GetPlayerJoin();
  if (!join) {
    co_return; /* not a player join event (should not happen) */
  }

  const std::string name(join->player.GetName().get_view());
  const std::string message = "Welcome to the server, " + name + "!";
  join->player.SendSystemMessage(api::text::TextComponent::Text(message), false);
  co_return;
}

pumpkin::Metadata get_metadata() {
  return {
      .name = "welcome-cpp",
      .version = "0.1.0",
      .description = "Example: welcomes players when they join (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  /* register_event is a small helper in pumpkin_api.hpp. */
  pumpkin::register_event(context, on_player_join,
                          api::event::EventType::kPlayerJoin,
                          api::event::EventPriority::kNormal, false);
  api::logging::Log(api::logging::Level::kInfo, "[welcome-cpp] loaded");
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
