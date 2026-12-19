/*
 * 01 - Hello, plugin (C)
 *
 * The smallest useful Pumpkin plugin:
 *   - tells the server who it is (get_metadata)
 *   - logs a line when it is loaded (on_load)
 *   - logs a line when it is unloaded (on_unload)
 *
 * Build with wasi-sdk 34:
 *   wasm32-wasip3-clang -Oz -I$PUMPKIN_API_DIR/include \
 *       $PUMPKIN_API_DIR/lib/libpumpkin-api.a main.c \
 *       -o hello-c.wasm -mexec-model=reactor
 */
#include "pumpkin_api.h"
#include <stdio.h>

/* Send a message to the server console at INFO level. */
static void log_info(const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &text);
  plugin_string_free(&text);
}

/* 1. Describe the plugin. Shown by "/plugin list" in game. */
static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "hello-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "My first Pumpkin plugin, written in C.",
      .dependencies = NULL,
      .dependencies_count = 0,
      .permissions = NULL,
      .permissions_count = 0,
  };
  return metadata;
}

/* 2. Called once when the server loads the plugin. */
static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_context_drop_own(context); /* not needed in this example */
  log_info("[hello-c] loaded!");

  /* on_load is an "async" export: report how it ended, then return EXIT. */
  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = false;
  exports_plugin_on_load_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* 3. Called once when the plugin is unloaded or the server stops. */
static plugin_callback_code_t on_unload(plugin_own_context_t context) {
  pumpkin_plugin_context_context_drop_own(context);
  log_info("[hello-c] unloaded, goodbye!");

  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = false;
  exports_plugin_on_unload_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* 4. Hand our functions to the generated glue code. */
REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_unload = on_unload,
}))
