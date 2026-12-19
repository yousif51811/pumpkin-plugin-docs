/*
 * Scenario 4 - Count joins and remember them (C)
 *
 * The same plugin as scenarios/cpp/join_counter.cpp, in C.
 * The file ends up at plugins/data/join-counter-c/joins.txt
 *
 * Build: see examples/Makefile (target build/scenarios/c/join_counter.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>
#include <stdio.h>

static int g_joins = 0;
static char g_count_path[512];

static void load_count(void) {
  FILE *file = fopen(g_count_path, "r");
  if (file != NULL) {
    if (fscanf(file, "%d", &g_joins) != 1) {
      g_joins = 0;
    }
    fclose(file);
  }
}

static void save_count(void) {
  FILE *file = fopen(g_count_path, "w");
  if (file != NULL) {
    fprintf(file, "%d\n", g_joins);
    fclose(file);
  }
}

static plugin_callback_code_t on_player_join(uint32_t handler_id,
                                             plugin_own_server_instance_t server,
                                             plugin_borrow_event_t event) {
  (void)handler_id;

  pumpkin_plugin_event_player_join_event_t join = {0};
  if (pumpkin_plugin_event_method_event_get_player_join(event, &join)) {
    g_joins++;
    save_count();

    char message[128];
    snprintf(message, sizeof(message), "You are visitor #%d!", g_joins);
    plugin_string_t message_str;
    plugin_string_dup(&message_str, message);
    pumpkin_plugin_text_own_text_component_t text =
        pumpkin_plugin_text_static_text_component_text(&message_str);
    plugin_string_free(&message_str);
    pumpkin_plugin_player_method_player_send_system_message(
        pumpkin_plugin_player_borrow_player(join.player), text, false);

    pumpkin_plugin_player_player_drop_own(join.player);
    pumpkin_plugin_text_text_component_drop_own(join.join_message);
  }

  pumpkin_plugin_server_server_drop_own(server);
  exports_plugin_handle_event_return();
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  /* Without these two entries the server blocks file access. */
  static const char *permissions[] = {"fs.read.data", "fs.write.data"};
  pumpkin_metadata_t metadata = {
      .name = "join-counter-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Scenario: counts joins and saves the number (C).",
      .permissions = permissions,
      .permissions_count = 2,
  };
  return metadata;
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  /* Ask the server where our data folder is. */
  plugin_string_t folder = {0};
  pumpkin_plugin_context_method_context_get_data_folder(ctx, &folder);
  snprintf(g_count_path, sizeof(g_count_path), "%.*s/joins.txt",
           (int)folder.len, (const char *)folder.ptr);
  plugin_string_free(&folder);

  load_count();
  char message[128];
  snprintf(message, sizeof(message), "[join-counter-c] joins so far: %d", g_joins);
  plugin_string_t message_str;
  plugin_string_dup(&message_str, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &message_str);
  plugin_string_free(&message_str);

  pumpkin_plugin_context_method_context_register_event(
      ctx, (uint32_t)(uintptr_t)&on_player_join,
      PUMPKIN_PLUGIN_EVENT_EVENT_TYPE_PLAYER_JOIN,
      PUMPKIN_PLUGIN_EVENT_EVENT_PRIORITY_NORMAL, false);

  pumpkin_plugin_context_context_drop_own(context);
  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = false;
  exports_plugin_on_load_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .handle_event = on_player_join,
}))
