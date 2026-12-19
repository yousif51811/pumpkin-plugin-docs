/*
 * Scenario 1 - Protect a region around spawn (C++)
 *
 * Cancels block breaking inside a box around the world spawn, and tells the
 * player why. Shows:
 *   - a blocking event handler (blocking = true) that edits the event
 *   - reading BlockBreakEvent: block position, player, block id
 *   - writing the event back so the server sees "cancelled = true"
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/protect_region.wasm)
 */
#include "pumpkin_api.hpp"

namespace api = pumpkin::plugin;

/* The protected box: 17 x 17 blocks around x=0, z=0, full height. */
static bool is_protected(const api::common::BlockPos &pos) {
  return pos.x >= -8 && pos.x <= 8 && pos.z >= -8 && pos.z <= 8;
}

static wit::Task<void> on_block_break(api::server::Server,
                                      const api::event::Event &event) {
  /* SHARP EDGE (wit-bindgen 0.64.1): re-wrap the borrowed event. */
  const api::event::Event borrowed{wit::ResourceImportBase{
      static_cast<int32_t>(reinterpret_cast<uintptr_t>(&event))}};

  auto data = borrowed.GetBlockBreak();
  if (!data || data->cancelled || !is_protected(data->block_pos)) {
    co_return;
  }

  if (data->player) {
    data->player->SendSystemMessage(
        api::text::TextComponent::Text("You cannot break blocks near spawn."), false);
  }

  data->cancelled = true;
  /* Hand the edited event back. Blocking handlers make the server use it. */
  (void)borrowed.SetBlockBreak(std::move(*data));
  co_return;
}

pumpkin::Metadata get_metadata() {
  return {
      .name = "protect-spawn-cpp",
      .version = "0.1.0",
      .description = "Scenario: cancels block breaking near spawn (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  /* blocking = true is required, otherwise our change is thrown away. */
  pumpkin::register_event(context, on_block_break, api::event::EventType::kBlockBreak,
                          api::event::EventPriority::kNormal, true);
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
