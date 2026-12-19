/*
 * 03 - Listen to an event (C)
 *
 * Every time a player joins, this plugin sends them a welcome message.
 * Shows:
 *   - registering an event handler in on_load
 *   - reading the PlayerJoinEvent data
 *   - dropping owned handles when you are done with them
 *
 * Build with wasi-sdk 34:
 *   wasm32-wasip3-clang -Oz -I$PUMPKIN_API_DIR/include \
 *       $PUMPKIN_API_DIR/lib/libpumpkin-api.a main.c \
 *       -o events-c.wasm -mexec-model=reactor
 */
#include "pumpkin_api.h"
#include <stdint.h>

static plugin_callback_code_t finish_load(void) {
  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = false;
  exports_plugin_on_load_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* Runs on the game's thread every time somebody joins. Keep it quick! */
static plugin_callback_code_t on_player_join(uint32_t handler_id,
                                             plugin_own_server_instance_t server,
                                             plugin_borrow_event_t event) {
  (void)handler_id;

  /* Copy the event data out. "join" owns a player and a text component now. */
  pumpkin_plugin_event_player_join_event_t join = {0};
  if (pumpkin_plugin_event_method_event_get_player_join(event, &join)) {
    plugin_string_t text_str;
    plugin_string_dup(&text_str, "Welcome to the server!");
    pumpkin_plugin_text_own_text_component_t text =
        pumpkin_plugin_text_static_text_component_text(&text_str);
    plugin_string_free(&text_str);

    /* Send it to the player who joined. */
    pumpkin_plugin_player_method_player_send_system_message(
        pumpkin_plugin_player_borrow_player(join.player), text, false);

    /* We own join.player and join.join_message, so release them. */
    pumpkin_plugin_player_player_drop_own(join.player);
    pumpkin_plugin_text_text_component_drop_own(join.join_message);
  }

  pumpkin_plugin_server_server_drop_own(server);
  exports_plugin_handle_event_return();
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "welcome-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Example: welcomes players when they join (C).",
  };
  return metadata;
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  /* Ask the server to call on_player_join for every PlayerJoin event. */
  pumpkin_plugin_context_method_context_register_event(
      ctx, (uint32_t)(uintptr_t)&on_player_join,
      PUMPKIN_PLUGIN_EVENT_EVENT_TYPE_PLAYER_JOIN,
      PUMPKIN_PLUGIN_EVENT_EVENT_PRIORITY_NORMAL, false);

  pumpkin_plugin_context_context_drop_own(context);
  return finish_load();
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .handle_event = on_player_join,
}))
