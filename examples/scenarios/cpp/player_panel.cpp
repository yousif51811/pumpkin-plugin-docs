/*
 * Scenario 11 - Player info panel (/panel) (C++)
 *
 * Reads a big slice of the Player API and prints it in chat:
 *
 *   - name, UUID, game mode, permission level
 *   - health / max health, food level, experience level + progress
 *   - ping, locale, position, rotation
 *   - current world name + dimension
 *   - flying / sneaking / sprinting / on-ground flags, skin part mask
 *
 * Also shows two tiny synchronous setters:
 *   /panel fly    toggle flying
 *   /panel heal   restore health to the player's max health
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/player_panel.wasm)
 */
#include "pumpkin_api.hpp"

#include <cstdio>
#include <string>
#include <string_view>

namespace api = pumpkin::plugin;

static const char *gamemode_name(api::common::GameMode mode) {
  switch (mode) {
  case api::common::GameMode::kSurvival:
    return "survival";
  case api::common::GameMode::kCreative:
    return "creative";
  case api::common::GameMode::kAdventure:
    return "adventure";
  case api::common::GameMode::kSpectator:
    return "spectator";
  }
  return "unknown";
}

static std::string format_xyz(double x, double y, double z, int precision) {
  char buffer[128];
  if (precision == 1) {
    std::snprintf(buffer, sizeof(buffer), "%.1f, %.1f, %.1f", x, y, z);
  } else {
    std::snprintf(buffer, sizeof(buffer), "%.2f, %.2f, %.2f", x, y, z);
  }
  return buffer;
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
panel_show(api::command::CommandSender sender, api::server::Server,
           api::command::ConsumedArgs) {
  auto maybe_player = sender.AsPlayer();
  if (!maybe_player) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Only a player can use /panel."));
    co_return 0;
  }
  api::player::Player &player = *maybe_player;

  const std::string name = player.GetName().to_string();
  const std::string uuid = api::uuid::ToString(player.GetId()).to_string();
  const std::string locale = player.GetLocale().to_string();
  const std::string gamemode = gamemode_name(player.GetGamemode());

  auto [x, y, z] = player.GetPosition();
  const float yaw = player.GetYaw();
  const float pitch = player.GetPitch();

  auto world = player.GetWorld();
  const std::string world_name = world.GetName().to_string();
  const std::string dimension = world.GetDimension().to_string();

  char line[320];

  sender.SendSystemMessage(api::text::TextComponent::FromLegacyString(
      "§6[Panel] §f" + name + " §7(" + uuid + ")"));

  std::snprintf(line, sizeof(line), "Game mode: %s | permission level: %d",
                gamemode.c_str(),
                static_cast<int>(player.GetPermissionLevel()));
  sender.SendSystemMessage(api::text::TextComponent::Text(line));

  std::snprintf(line, sizeof(line),
                "Health: %.1f / %.1f | food: %u | XP level: %d (%.0f%%)",
                player.GetHealth(), player.GetMaxHealth(),
                static_cast<unsigned>(player.GetFoodLevel()),
                player.GetExperienceLevel(),
                player.GetExperienceProgress() * 100.0f);
  sender.SendSystemMessage(api::text::TextComponent::Text(line));

  std::snprintf(line, sizeof(line), "Ping: %u ms | locale: %s",
                player.GetPing(), locale.c_str());
  sender.SendSystemMessage(api::text::TextComponent::Text(line));

  std::snprintf(line, sizeof(line), "Position: %s | yaw %.1f pitch %.1f",
                format_xyz(x, y, z, 2).c_str(), yaw, pitch);
  sender.SendSystemMessage(api::text::TextComponent::Text(line));

  std::snprintf(line, sizeof(line), "World: %s (%s)", world_name.c_str(),
                dimension.c_str());
  sender.SendSystemMessage(api::text::TextComponent::Text(line));

  std::snprintf(line, sizeof(line),
                "Flying: %s | sneaking: %s | sprinting: %s | on ground: %s",
                player.IsFlying() ? "yes" : "no",
                player.IsSneaking() ? "yes" : "no",
                player.IsSprinting() ? "yes" : "no",
                player.IsOnGround() ? "yes" : "no");
  sender.SendSystemMessage(api::text::TextComponent::Text(line));

  std::snprintf(line, sizeof(line), "Skin parts mask: %d",
                static_cast<int>(player.GetSkinParts()));
  sender.SendSystemMessage(api::text::TextComponent::Text(line));
  co_return 1;
}

static int32_t toggle_fly(api::command::CommandSender &sender,
                          api::player::Player &player) {
  const bool flying = player.IsFlying();
  player.SetFlying(!flying);
  sender.SendSystemMessage(api::text::TextComponent::Text(
      flying ? "Flying disabled." : "Flying enabled."));
  return 1;
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
panel_fly(api::command::CommandSender sender, api::server::Server,
          api::command::ConsumedArgs) {
  auto maybe_player = sender.AsPlayer();
  if (!maybe_player) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Only a player can use /panel fly."));
    co_return 0;
  }
  co_return toggle_fly(sender, *maybe_player);
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
panel_heal(api::command::CommandSender sender, api::server::Server,
           api::command::ConsumedArgs) {
  auto maybe_player = sender.AsPlayer();
  if (!maybe_player) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Only a player can use /panel heal."));
    co_return 0;
  }
  const float max_health = maybe_player->GetMaxHealth();
  maybe_player->SetHealth(max_health);
  char message[96];
  std::snprintf(message, sizeof(message), "Health restored to %.1f.",
                max_health);
  sender.SendSystemMessage(api::text::TextComponent::Text(message));
  co_return 1;
}

pumpkin::Metadata get_metadata() {
  return {
      .name = "player-panel-cpp",
      .version = "0.1.0",
      .description = "Scenario: inspect and tweak player state with /panel (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  if (!context
           .RegisterPermission({
               .node = wit::string::from_view("player-panel-cpp:use"),
               .description =
                   wit::string::from_view("Allows using /panel"),
               .default_ = {api::permission::PermissionDefault::Allow{}},
               .children = {},
           })
           .has_value()) {
    co_return std::expected<void, wit::string>{
        std::unexpect,
        wit::string::from_view("could not register permission player-panel-cpp:use")};
  }

  static constexpr std::string_view names[] = {"panel"};
  api::command::Command command(names, "Show player information");
  pumpkin::execute_with_handler(command, panel_show);

  auto fly = api::command::CommandNode::Literal("fly");
  pumpkin::execute_with_handler(fly, panel_fly);
  command.Then(std::move(fly));

  auto heal = api::command::CommandNode::Literal("heal");
  pumpkin::execute_with_handler(heal, panel_heal);
  command.Then(std::move(heal));

  co_await context.RegisterCommand(std::move(command),
                                   wit::string::from_view("player-panel-cpp:use"));
  co_return std::expected<void, wit::string>{};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
