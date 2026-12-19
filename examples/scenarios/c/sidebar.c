/*
 * Scenario 3 - A sidebar scoreboard (C)
 *
 * The same plugin as scenarios/cpp/sidebar.cpp, in C.
 *
 * Build: see examples/Makefile (target build/scenarios/c/sidebar.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "sidebar-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Scenario: a sidebar scoreboard (C).",
  };
  return metadata;
}

/* Add one text line to the objective. */
static void add_line(pumpkin_plugin_scoreboard_borrow_scoreboard_t board,
                     plugin_string_t *objective, const char *text, int32_t score) {
  plugin_string_t line;
  plugin_string_dup(&line, text);
  pumpkin_plugin_scoreboard_method_scoreboard_update_score(
      board, &line, objective, score, NULL);
  plugin_string_free(&line);
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  pumpkin_plugin_context_own_server_t server =
      pumpkin_plugin_context_method_context_get_server(ctx);
  pumpkin_plugin_context_context_drop_own(context);

  plugin_string_t world_name;
  plugin_string_dup(&world_name, "minecraft:overworld");
  pumpkin_plugin_server_own_world_t world = {0};
  bool found = pumpkin_plugin_server_method_server_get_world_by_name(
      pumpkin_plugin_server_borrow_server(server), &world_name, &world);
  plugin_string_free(&world_name);
  pumpkin_plugin_server_server_drop_own(server);

  if (!found) {
    plugin_string_t message;
    plugin_string_dup(&message, "[sidebar-c] overworld not found");
    pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_ERROR, &message);
    plugin_string_free(&message);
  } else {
    pumpkin_plugin_world_own_scoreboard_t board =
        pumpkin_plugin_world_method_world_get_scoreboard(
            pumpkin_plugin_world_borrow_world(world));
    pumpkin_plugin_scoreboard_borrow_scoreboard_t view =
        pumpkin_plugin_scoreboard_borrow_scoreboard(board);

    plugin_string_t objective;
    plugin_string_dup(&objective, "pumpkin_info");
    plugin_string_t title;
    plugin_string_dup(&title, "Server Info");
    pumpkin_plugin_text_own_text_component_t title_text =
        pumpkin_plugin_text_static_text_component_text(&title);
    plugin_string_free(&title);

    /* NULL means "no custom number format". */
    pumpkin_plugin_scoreboard_method_scoreboard_add_objective(
        view, &objective, title_text,
        PUMPKIN_PLUGIN_SCOREBOARD_RENDER_TYPE_INTEGER, NULL);
    pumpkin_plugin_scoreboard_method_scoreboard_set_display_slot(
        view, PUMPKIN_PLUGIN_SCOREBOARD_DISPLAY_SLOT_SIDEBAR, &objective);

    add_line(view, &objective, "§aWelcome!", 2);
    add_line(view, &objective, "§eHave fun", 1);

    plugin_string_free(&objective);
    pumpkin_plugin_scoreboard_scoreboard_drop_own(board);
    pumpkin_plugin_world_world_drop_own(world);
  }

  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = false;
  exports_plugin_on_load_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
}))
