/*
 * 04 - Run code on a timer (C)
 *
 * Logs a line every 60 seconds, starting 10 seconds after load.
 * Minecraft runs 20 game ticks per second, so:
 *   200 ticks  = 10 seconds (first run)
 *   1200 ticks = 60 seconds (every run after that)
 *
 * Build with wasi-sdk 34:
 *   wasm32-wasip3-clang -Oz -I$PUMPKIN_API_DIR/include \
 *       $PUMPKIN_API_DIR/lib/libpumpkin-api.a main.c \
 *       -o scheduler-c.wasm -mexec-model=reactor
 */
#include "pumpkin_api.h"
#include <stdint.h>

static uint32_t g_task_id = 0;

static void log_info(const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &text);
  plugin_string_free(&text);
}

/* Runs every time the timer fires. */
static plugin_callback_code_t announce_task(uint32_t handler_id,
                                            plugin_own_server_instance_t server) {
  (void)handler_id;
  log_info("[announce-c] tick: this server runs Pumpkin plugins!");

  pumpkin_plugin_server_server_drop_own(server);
  exports_plugin_handle_task_return();
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "announce-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Example: a repeating timer task (C).",
  };
  return metadata;
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_context_drop_own(context);

  /* Our C function pointer is used as the handler id. */
  g_task_id = pumpkin_plugin_scheduler_schedule_repeating_task(
      (uint32_t)(uintptr_t)&announce_task, 200, 1200);

  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = false;
  exports_plugin_on_load_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static plugin_callback_code_t on_unload(plugin_own_context_t context) {
  pumpkin_plugin_context_context_drop_own(context);
  if (g_task_id != 0) {
    pumpkin_plugin_scheduler_cancel_task(g_task_id);
    g_task_id = 0;
  }
  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = false;
  exports_plugin_on_unload_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_unload = on_unload,
    .handle_task = announce_task,
}))
