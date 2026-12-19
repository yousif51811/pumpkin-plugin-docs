/*
 * Scenario 8 - Welcome kit on join (C++)
 *
 * Every time a player joins, this plugin:
 *   - shows a title + subtitle with custom timing
 *   - plays the level-up sound and happy-villager particles
 *   - gives them a diamond sword and 8 golden apples
 *   - teleports them to the world spawn
 *   - sends a short action-bar message
 *
 * Shows a non-blocking event handler that awaits async Player/Inventory
 * calls (Give item and Teleport both suspend).
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/welcome_kit.wasm)
 */
#include "pumpkin_api.hpp"
#include <string>
#include <tuple>
#include <optional>

namespace api = pumpkin::plugin;

static wit::Task<void> on_player_join(api::server::Server,
                                      const api::event::Event &event) {
  /* SHARP EDGE (wit-bindgen 0.64.1): re-wrap the borrowed event. */
  const api::event::Event borrowed{wit::ResourceImportBase{
      static_cast<int32_t>(reinterpret_cast<uintptr_t>(&event))}};
  auto join = borrowed.GetPlayerJoin();
  if (!join) {
    co_return;
  }

  api::player::Player &player = join->player;
  const std::string name = player.GetName().to_string();

  /* 1. Title, subtitle and timing (ticks: 20 ticks = 1 second). */
  player.SendTitleAnimation(5, 70, 15);
  player.ShowTitle(api::text::TextComponent::FromLegacyString(
      "§6Welcome, " + name + "!"));
  player.ShowSubtitle(api::text::TextComponent::Text(
      "Starter kit: diamond sword + golden apples"));

  /* 2. Sound and particles at the player's feet. */
  player.PlaySound(api::sounds::Sound::kEntityPlayerLevelup,
                   api::sounds::SoundCategory::kPlayers, 1.0f, 1.0f);
  auto [x, y, z] = player.GetPosition();
  player.SpawnParticles(api::particles::Particle::kHappyVillager,
                        std::tuple<double, double, double>{x, y + 1.0, z}, 24,
                        std::tuple<double, double, double>{0.5, 0.5, 0.5},
                        0.05f);

  /* 3. Put items into the player's inventory with the vanilla insertion
        order (selected hotbar slot, offhand, then main storage).
        GiveItem(item, drop_leftover=true) drops anything that does not fit
        and returns none; with false it would return the leftover stack. */
  auto inventory = player.GetInventory();
  auto leftover_sword = co_await inventory.GiveItem(
      api::item_stack::ItemStack{"minecraft:diamond_sword", 1}, true);
  auto leftover_apples = co_await inventory.GiveItem(
      api::item_stack::ItemStack{"minecraft:golden_apple", 8}, true);
  (void)leftover_sword;
  (void)leftover_apples;

  /* 4. Teleport to the world spawn (one block above the spawn block). */
  auto world = player.GetWorld();
  auto spawn = world.GetSpawnLocation();
  co_await player.Teleport(
      std::tuple<double, double, double>{spawn.pos.x + 0.5,
                                         spawn.pos.y + 1.0,
                                         spawn.pos.z + 0.5},
      std::optional<float>{spawn.yaw}, std::optional<float>{spawn.pitch},
      std::move(world));

  /* 5. Action-bar reminder. */
  player.ShowActionbar(api::text::TextComponent::Text(
      "Welcome! Type /skin, /panel or /clock if the plugin is installed."));
  co_return;
}

pumpkin::Metadata get_metadata() {
  return {
      .name = "welcome-kit-cpp",
      .version = "0.1.0",
      .description = "Scenario: titles, sounds, items and teleport on join (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  pumpkin::register_event(context, on_player_join,
                          api::event::EventType::kPlayerJoin,
                          api::event::EventPriority::kNormal, false);
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
