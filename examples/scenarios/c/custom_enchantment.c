/*
 * Scenario 2 - Register a custom enchantment (C)
 *
 * The same plugin as scenarios/cpp/custom_enchantment.cpp, in C.
 * Registering is async, so on_load starts it and on_load_callback finishes.
 *
 * Build: see examples/Makefile (target build/scenarios/c/custom_enchantment.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>

/* Keep the manager alive until the async call has finished. */
static pumpkin_plugin_enchantments_own_enchantment_manager_t g_manager;
static pumpkin_plugin_enchantments_result_void_string_t g_result = {0};
static plugin_waitable_set_t g_wait_set = 0;
static bool g_waiting = false;

static void log_message(pumpkin_plugin_logging_level_t level, const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(level, &text);
  plugin_string_free(&text);
}

static plugin_callback_code_t finish_load(bool ok, const char *error) {
  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  result.is_err = !ok;
  if (!ok) {
    plugin_string_dup(&result.val.err, error);
  }
  exports_plugin_on_load_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  /* 1. Get the enchantment manager from the server. */
  pumpkin_plugin_context_own_server_t server =
      pumpkin_plugin_context_method_context_get_server(ctx);
  g_manager = pumpkin_plugin_server_method_server_get_enchantment_manager(
      pumpkin_plugin_server_borrow_server(server));
  pumpkin_plugin_server_server_drop_own(server);
  pumpkin_plugin_context_context_drop_own(context);

  /* 2. Fill in the enchantment description. Strings are copied by malloc,
        so we free them after the call has returned. */
  static pumpkin_plugin_enchantments_attribute_modifier_slot_t slots[2];
  slots[0] = PUMPKIN_PLUGIN_ENCHANTMENTS_ATTRIBUTE_MODIFIER_SLOT_MAIN_HAND;
  slots[1] = PUMPKIN_PLUGIN_ENCHANTMENTS_ATTRIBUTE_MODIFIER_SLOT_OFF_HAND;

  plugin_string_t exclusive_id;
  plugin_string_dup(&exclusive_id, "minecraft:sharpness");

  plugin_string_t description_str;
  plugin_string_dup(&description_str, "Lifesteal");

  pumpkin_plugin_enchantments_custom_enchantment_t enchantment = {0};
  plugin_string_dup(&enchantment.id, "example:lifesteal");
  enchantment.description =
      pumpkin_plugin_text_static_text_component_text(&description_str);
  enchantment.max_level = 3;
  enchantment.anvil_cost = 4;
  plugin_string_dup(&enchantment.supported_items,
                    "#minecraft:enchantable/weapon");
  enchantment.weight = 5;
  enchantment.slots.ptr = slots;
  enchantment.slots.len = 2;
  enchantment.exclusive_set.ptr = &exclusive_id;
  enchantment.exclusive_set.len = 1;

  pumpkin_plugin_enchantments_method_enchantment_manager_register_enchantment_args_t args = {0};
  args.self = pumpkin_plugin_enchantments_borrow_enchantment_manager(g_manager);
  args.enchantment = enchantment;

  /* 3. Start the async call. The result is written into g_result when done. */
  plugin_subtask_status_t status =
      pumpkin_plugin_enchantments_method_enchantment_manager_register_enchantment(
          &args, &g_result);

  plugin_string_free(&description_str);
  plugin_string_free(&exclusive_id);

  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    pumpkin_plugin_enchantments_enchantment_manager_drop_own(g_manager);
    if (g_result.is_err) {
      log_message(PUMPKIN_PLUGIN_LOGGING_LEVEL_ERROR, "Could not register example:lifesteal");
      plugin_string_free(&g_result.val.err);
      g_result.is_err = false;
      return finish_load(true, NULL);
    }
    log_message(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, "Registered example:lifesteal");
    return finish_load(true, NULL);
  }

  g_wait_set = plugin_waitable_set_new();
  plugin_waitable_join(PLUGIN_SUBTASK_HANDLE(status), g_wait_set);
  g_waiting = true;
  return PLUGIN_CALLBACK_CODE_WAIT(g_wait_set);
}

static plugin_callback_code_t on_load_callback(plugin_event_t *event) {
  if (!g_waiting) {
    return PLUGIN_CALLBACK_CODE_EXIT;
  }
  g_waiting = false;

  plugin_waitable_join(event->waitable, 0);
  plugin_subtask_drop(event->waitable);
  plugin_waitable_set_drop(g_wait_set);
  g_wait_set = 0;

  /* The (static) result is now filled in; the manager can be released. */
  pumpkin_plugin_enchantments_enchantment_manager_drop_own(g_manager);

  if (PLUGIN_WAITABLE_STATE(event->code) != PLUGIN_WAITABLE_COMPLETED) {
    return finish_load(false, "enchantment registration was cancelled");
  }
  if (g_result.is_err) {
    log_message(PUMPKIN_PLUGIN_LOGGING_LEVEL_ERROR, "Could not register example:lifesteal");
    plugin_string_free(&g_result.val.err);
    g_result.is_err = false;
  } else {
    log_message(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, "Registered example:lifesteal");
  }
  return finish_load(true, NULL);
}

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "lifesteal-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Scenario: registers a custom enchantment (C).",
  };
  return metadata;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_load_callback = on_load_callback,
}))
