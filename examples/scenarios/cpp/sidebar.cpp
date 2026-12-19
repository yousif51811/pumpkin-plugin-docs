/*
 * Scenario 3 - A sidebar scoreboard (C++)
 *
 * Puts a small "Server Info" panel on the right side of every player's screen.
 * Shows:
 *   - grabbing a world and its scoreboard
 *   - creating an objective, showing it in the sidebar slot
 *   - adding lines (scores attached to fake player names)
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/sidebar.wasm)
 */
#include "pumpkin_api.hpp"

namespace api = pumpkin::plugin;

pumpkin::Metadata get_metadata() {
  return {
      .name = "sidebar-cpp",
      .version = "0.1.0",
      .description = "Scenario: a sidebar scoreboard (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  /* The scoreboard belongs to a world. Every world has its own. */
  auto world = context.GetServer().GetWorldByName("minecraft:overworld");
  if (!world) {
    api::logging::Log(api::logging::Level::kError, "[sidebar-cpp] overworld not found");
    co_return {};
  }
  auto board = world->GetScoreboard();

  /* 1. An objective is a named column. RenderType::kInteger shows numbers. */
  board.AddObjective("pumpkin_info",
                     api::text::TextComponent::Text("Server Info"),
                     api::scoreboard::RenderType::kInteger, std::nullopt);

  /* 2. Show that objective in the sidebar (right side of the screen). */
  board.SetDisplaySlot(api::scoreboard::DisplaySlot::kSidebar, "pumpkin_info");

  /* 3. Each line is a fake player name with a score. Higher score = higher
        up. "§" codes colour the text, like in Minecraft chat. */
  board.UpdateScore("§aWelcome!", "pumpkin_info", 2, std::nullopt);
  board.UpdateScore("§eHave fun", "pumpkin_info", 1, std::nullopt);

  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
