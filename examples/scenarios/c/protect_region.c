/*
 * Scenario 1 - Protect a region around spawn (C)
 *
 * The same plugin as scenarios/cpp/protect_region.cpp, in C.
 *
 * Build: see examples/Makefile (target build/scenarios/c/protect_region.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>

static bool is_protected(const pumpkin_plugin_event_block_pos_t *pos) {
  return pos->x >= -8 && pos->x <= 8 && pos->z >= -8 && pos->z <= 8;
}

static plugin_callback_code_t on_block_break(uint32_t handler_id,
                                             plugin_own_server_instance_t server,
                                             plugin_borrow_event_t event) {
  (void)handler_id;

  pumpkin_plugin_event_block_break_event_t data = {0};
  if (pumpkin_plugin_event_method_event_get_block_break(event, &data)) {
    if (!data.cancelled && is_protected(&data.block_pos)) {
      if (data.player.is_some) {
        plugin_string_t message_str;
        plugin_string_dup(&message_str, "You cannot break blocks near spawn.");
        pumpkin_plugin_text_own_text_component_t text =
            pumpkin_plugin_text_static_text_component_text(&message_str);
        plugin_string_free(&message_str);
        pumpkin_plugin_player_method_player_send_system_message(
            pumpkin_plugin_player_borrow_player(data.player.val), text, false);
      }

      data.cancelled = true;
      /* Hand the edited event back. This consumes the handles inside data,
         so do NOT also call ..._block_break_event_free on it. */
      pumpkin_plugin_event_method_event_set_block_break(event, &data);
    } else {
      /* Not protected: nothing to change, so just release the data. */
      pumpkin_plugin_event_block_break_event_free(&data);
    }
  }

  pumpkin_plugin_server_server_drop_own(server);
  exports_plugin_handle_event_return();
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "protect-spawn-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Scenario: cancels block breaking near spawn (C).",
  };
  return metadata;
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  /* blocking = true is required, otherwise our change is thrown away. */
  pumpkin_plugin_context_method_context_register_event(
      ctx, (uint32_t)(uintptr_t)&on_block_break,
      PUMPKIN_PLUGIN_EVENT_EVENT_TYPE_BLOCK_BREAK,
      PUMPKIN_PLUGIN_EVENT_EVENT_PRIORITY_NORMAL, true);

  pumpkin_plugin_context_context_drop_own(context);
  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = false;
  exports_plugin_on_load_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .handle_event = on_block_break,
}))
