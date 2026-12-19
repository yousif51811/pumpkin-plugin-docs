/*
 * Scenario 10 - World time and weather (/clock) (C++)
 *
 * Adds a /clock command that reads and changes the sender's current world:
 *
 *   /clock            show the world name, dimension, time and weather
 *   /clock day        set the time to 1000 ticks (morning)
 *   /clock noon       set the time to 6000 ticks
 *   /clock night      set the time to 13000 ticks
 *   /clock clear      stop rain and thunder
 *   /clock rain       start rain, stop thunder
 *   /clock storm      start rain and thunder
 *
 * SetTimeOfDay, IsRaining, GetName, ... are synchronous. SetRaining and
 * SetThundering are async (wit::Task<void>), so the weather commands
 * co_await them. Every weather change is broadcast to the whole world with
 * World::BroadcastSystemMessage.
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/world_clock.wasm)
 */
#include "pumpkin_api.hpp"

#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

namespace api = pumpkin::plugin;

enum ClockAction {
  kShow = 0,
  kDay,
  kNoon,
  kNight,
  kClear,
  kRain,
  kStorm,
};

static std::string weather_name(bool raining, bool thundering) {
  if (thundering) {
    return "thunderstorm";
  }
  return raining ? "raining" : "clear";
}

/* Shared implementation for all /clock subcommands. */
static wit::Task<std::expected<int32_t, api::command::CommandError>>
run_clock(api::command::CommandSender sender, ClockAction action) {
  auto maybe_world = sender.World();
  if (!maybe_world) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "This command needs a world (run it as a player)."));
    co_return 0;
  }
  api::world::World world = std::move(*maybe_world);
  const std::string who = sender.GetName().to_string();

  if (action == kShow) {
    const uint64_t time = world.GetTimeOfDay();
    const bool raining = world.IsRaining();
    const bool thundering = world.IsThundering();
    const std::string name = world.GetName().to_string();
    const std::string dimension = world.GetDimension().to_string();

    char buffer[256];
    std::snprintf(buffer, sizeof(buffer),
                  "World %s (%s): time %llu (day time %llu/24000), "
                  "weather %s",
                  name.c_str(), dimension.c_str(),
                  static_cast<unsigned long long>(time),
                  static_cast<unsigned long long>(time % 24000),
                  weather_name(raining, thundering).c_str());
    sender.SendSystemMessage(api::text::TextComponent::Text(buffer));
    co_return 1;
  }

  if (action == kDay || action == kNoon || action == kNight) {
    uint64_t time = 1000;
    const char *label = "day";
    if (action == kNoon) {
      time = 6000;
      label = "noon";
    } else if (action == kNight) {
      time = 13000;
      label = "night";
    }
    world.SetTimeOfDay(time);

    const std::string message =
        "[clock] " + who + " set the time to " + label + " (" +
        std::to_string(time) + ")";
    world.BroadcastSystemMessage(
        api::text::TextComponent::FromLegacyString(message), false);
    co_return 1;
  }

  /* Weather actions. Both calls suspend, so await each in turn. */
  bool raining = false;
  bool thundering = false;
  if (action == kRain) {
    raining = true;
  } else if (action == kStorm) {
    raining = true;
    thundering = true;
  }
  co_await world.SetRaining(raining);
  co_await world.SetThundering(thundering);

  const std::string message =
      "[clock] " + who + " changed the weather to " +
      weather_name(raining, thundering);
  world.BroadcastSystemMessage(
      api::text::TextComponent::FromLegacyString(message), false);
  co_return 1;
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
clock_show(api::command::CommandSender sender, api::server::Server,
           api::command::ConsumedArgs) {
  co_return co_await run_clock(std::move(sender), kShow);
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
clock_day(api::command::CommandSender sender, api::server::Server,
          api::command::ConsumedArgs) {
  co_return co_await run_clock(std::move(sender), kDay);
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
clock_noon(api::command::CommandSender sender, api::server::Server,
           api::command::ConsumedArgs) {
  co_return co_await run_clock(std::move(sender), kNoon);
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
clock_night(api::command::CommandSender sender, api::server::Server,
            api::command::ConsumedArgs) {
  co_return co_await run_clock(std::move(sender), kNight);
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
clock_clear(api::command::CommandSender sender, api::server::Server,
            api::command::ConsumedArgs) {
  co_return co_await run_clock(std::move(sender), kClear);
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
clock_rain(api::command::CommandSender sender, api::server::Server,
           api::command::ConsumedArgs) {
  co_return co_await run_clock(std::move(sender), kRain);
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
clock_storm(api::command::CommandSender sender, api::server::Server,
            api::command::ConsumedArgs) {
  co_return co_await run_clock(std::move(sender), kStorm);
}

pumpkin::Metadata get_metadata() {
  return {
      .name = "world-clock-cpp",
      .version = "0.1.0",
      .description =
          "Scenario: read and change world time and weather (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  /* Permission for /clock, allowed to everyone by default. */
  if (!context
           .RegisterPermission({
               .node = wit::string::from_view("world-clock-cpp:use"),
               .description =
                   wit::string::from_view("Allows using /clock"),
               .default_ = {api::permission::PermissionDefault::Allow{}},
               .children = {},
           })
           .has_value()) {
    co_return std::expected<void, wit::string>{
        std::unexpect,
        wit::string::from_view("could not register permission world-clock-cpp:use")};
  }

  /* /clock with literal subcommands. */
  static constexpr std::string_view names[] = {"clock"};
  api::command::Command command(names, "Inspect or change world time and weather");
  pumpkin::execute_with_handler(command, clock_show);

  auto day = api::command::CommandNode::Literal("day");
  pumpkin::execute_with_handler(day, clock_day);
  command.Then(std::move(day));

  auto noon = api::command::CommandNode::Literal("noon");
  pumpkin::execute_with_handler(noon, clock_noon);
  command.Then(std::move(noon));

  auto night = api::command::CommandNode::Literal("night");
  pumpkin::execute_with_handler(night, clock_night);
  command.Then(std::move(night));

  auto clear = api::command::CommandNode::Literal("clear");
  pumpkin::execute_with_handler(clear, clock_clear);
  command.Then(std::move(clear));

  auto rain = api::command::CommandNode::Literal("rain");
  pumpkin::execute_with_handler(rain, clock_rain);
  command.Then(std::move(rain));

  auto storm = api::command::CommandNode::Literal("storm");
  pumpkin::execute_with_handler(storm, clock_storm);
  command.Then(std::move(storm));

  co_await context.RegisterCommand(std::move(command),
                                   wit::string::from_view("world-clock-cpp:use"));
  co_return std::expected<void, wit::string>{};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
