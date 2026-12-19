/*
 * Scenario 2 - Register a custom enchantment (C++)
 *
 * Adds "example:lifesteal", a weapon enchantment with 3 levels that cannot be
 * combined with Sharpness. Shows:
 *   - getting the EnchantmentManager from the server
 *   - building lists (wit::vector) for the API
 *   - awaiting an async call (co_await) and handling its error
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/custom_enchantment.wasm)
 */
#include "pumpkin_api.hpp"

namespace api = pumpkin::plugin;

pumpkin::Metadata get_metadata() {
  return {
      .name = "lifesteal-cpp",
      .version = "0.1.0",
      .description = "Scenario: registers a custom enchantment (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  /* 1. The manager lives on the server. */
  api::enchantments::EnchantmentManager manager =
      context.GetServer().GetEnchantmentManager();

  /* 2. Lists are wit::vector: allocate first, then initialize each slot. */
  auto slots = wit::vector<api::enchantments::AttributeModifierSlot>::allocate(2);
  slots.initialize(0, api::enchantments::AttributeModifierSlot::kMainHand);
  slots.initialize(1, api::enchantments::AttributeModifierSlot::kOffHand);

  auto exclusive = wit::vector<wit::string>::allocate(1);
  exclusive.initialize(0, wit::string::from_view("minecraft:sharpness"));

  /* 3. Describe the enchantment. */
  api::enchantments::CustomEnchantment lifesteal{
      .id = wit::string::from_view("example:lifesteal"),
      .description = api::text::TextComponent::Text("Lifesteal"),
      .max_level = 3,
      .anvil_cost = 4,
      .supported_items = wit::string::from_view("#minecraft:enchantable/weapon"),
      .weight = 5,
      .slots = std::move(slots),
      .exclusive_set = std::move(exclusive),
  };

  /* 4. Registering can suspend, so we co_await it. */
  auto result = co_await manager.RegisterEnchantment(std::move(lifesteal));
  if (!result) {
    api::logging::Log(api::logging::Level::kError, result.error().get_view());
    co_return {}; /* plugin still loads; use co_return std::unexpected(...) to fail */
  }

  api::logging::Log(api::logging::Level::kInfo, "Registered example:lifesteal");
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
