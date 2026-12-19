/* Complete test plugin: /giftapple gives one apple. Demonstrates an async
 * inventory command with persistent C output storage, immediate completion,
 * callback completion, busy rejection and explicit overflow handling.
 * The permission defaults to Allow for a test server; restrict before deployment.
 */
#include "pumpkin_api.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void log_info(const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &text);
  plugin_string_free(&text);
}

/* Report the result of on_load (or on_unload) to the server. */
static plugin_callback_code_t finish_load(pumpkin_plugin_enchantments_result_void_string_t result) {
  exports_plugin_on_load_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* ---- 1. The command handler: runs when someone types /giftapple ---- */

/* One active gift operation per plugin. Every incoming invocation still owns
 * its own sender/server/args; a busy invocation is completed immediately. */
static plugin_own_command_sender_t gift_sender;
static pumpkin_plugin_player_own_player_inventory_t gift_inventory;
static pumpkin_plugin_inventory_option_own_item_stack_t gift_leftover;
static plugin_waitable_set_t gift_wait_set;
static bool gift_busy;

static void reply(plugin_own_command_sender_t sender, const char *message) {
  plugin_string_t str;
  plugin_string_dup(&str, message);
  pumpkin_plugin_text_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_text(&str);
  plugin_string_free(&str);
  pumpkin_plugin_command_method_command_sender_send_system_message(
      pumpkin_plugin_command_borrow_command_sender(sender), text);
}
static plugin_callback_code_t return_command(int32_t value) {
  plugin_result_s32_command_error_t result = {0};
  result.val.ok = value;
  exports_plugin_handle_command_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}
static plugin_callback_code_t finish_gift(bool completed) {
  reply(gift_sender, completed ? "Gave one apple; overflow drops at your feet."
                               : "Gift did not finish; check before retrying.");
  pumpkin_plugin_inventory_option_own_item_stack_free(&gift_leftover);
  memset(&gift_leftover, 0, sizeof(gift_leftover));
  pumpkin_plugin_inventory_player_inventory_drop_own(gift_inventory);
  pumpkin_plugin_command_command_sender_drop_own(gift_sender);
  gift_busy = false;
  return return_command(completed ? 1 : 0);
}
static plugin_callback_code_t gift_command(uint32_t command_id,
    plugin_own_command_sender_t sender, plugin_own_server_instance_t server,
    plugin_own_consumed_args_t args) {
  (void)command_id;
  pumpkin_plugin_server_server_drop_own(server);
  pumpkin_plugin_command_consumed_args_drop_own(args);
  if (gift_busy) {
    reply(sender, "Another gift is still pending; try again later.");
    pumpkin_plugin_command_command_sender_drop_own(sender);
    return return_command(0);
  }
  pumpkin_plugin_command_own_player_t player;
  if (!pumpkin_plugin_command_method_command_sender_as_player(
          pumpkin_plugin_command_borrow_command_sender(sender), &player)) {
    reply(sender, "Only players can receive an apple.");
    pumpkin_plugin_command_command_sender_drop_own(sender);
    return return_command(0);
  }
  gift_sender = sender;
  gift_busy = true;
  gift_inventory = pumpkin_plugin_player_method_player_get_inventory(
      pumpkin_plugin_player_borrow_player(player));
  pumpkin_plugin_player_player_drop_own(player);

  plugin_string_t id;
  plugin_string_dup(&id, "minecraft:apple");
  pumpkin_plugin_item_stack_own_item_stack_t stack =
      pumpkin_plugin_item_stack_constructor_item_stack(&id, 1);
  plugin_string_free(&id);
  /* true deliberately drops overflow. The result lives in static storage
   * because the host may fill it after this handler has returned WAIT. */
  plugin_subtask_status_t status =
      pumpkin_plugin_inventory_method_player_inventory_give_item(
          pumpkin_plugin_inventory_borrow_player_inventory(gift_inventory),
          stack, true, &gift_leftover);
  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED)
    return finish_gift(true);
  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED_CANCELLED)
    return finish_gift(false);
  gift_wait_set = plugin_waitable_set_new();
  plugin_waitable_join(PLUGIN_SUBTASK_HANDLE(status), gift_wait_set);
  return PLUGIN_CALLBACK_CODE_WAIT(gift_wait_set);
}
static plugin_callback_code_t gift_callback(plugin_event_t *event) {
  plugin_waitable_join(event->waitable, 0);
  plugin_subtask_drop(event->waitable);
  plugin_waitable_set_drop(gift_wait_set);
  gift_wait_set = 0;
  return finish_gift(PLUGIN_WAITABLE_STATE(event->code) == PLUGIN_WAITABLE_COMPLETED);
}


/* ---- 2. Registering the permission and the command in on_load ---- */

static plugin_waitable_set_t g_wait_set = 0;
static bool g_waiting = false;

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  /* Permission node "inventory-gift-c:use" (must start with "<plugin name>:"),
     granted to everyone by default. */
  pumpkin_plugin_context_permission_t permission = {0};
  plugin_string_dup(&permission.node, "inventory-gift-c:use");
  plugin_string_dup(&permission.description, "Allows using /giftapple");
  permission.default_.tag = PUMPKIN_PLUGIN_PERMISSION_PERMISSION_DEFAULT_ALLOW;
  plugin_string_t permission_error = {0};
  if (!pumpkin_plugin_context_method_context_register_permission(
          ctx, &permission, &permission_error)) {
    plugin_string_free(&permission_error);
    pumpkin_plugin_context_context_drop_own(context);
    pumpkin_plugin_enchantments_result_void_string_t failed = {0};
    failed.is_err = true;
    plugin_string_dup(&failed.val.err, "could not register permission inventory-gift-c:use");
    return finish_load(failed);
  }

  /* "/giftapple" - one required argument that may contain spaces. */
  plugin_string_t command_name;
  plugin_string_dup(&command_name, "giftapple");
  plugin_list_string_t names = {.ptr = &command_name, .len = 1};
  plugin_string_t command_description;
  plugin_string_dup(&command_description, "Give the caller one apple");
  pumpkin_plugin_context_own_command_t command =
      pumpkin_plugin_command_constructor_command(&names, &command_description);
  plugin_string_free(&command_name);
  plugin_string_free(&command_description);

  pumpkin_plugin_command_method_command_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command(command),
      (uint32_t)(uintptr_t)&gift_command);

  /* Register it. The result may arrive now or later. */
  plugin_string_t permission_name;
  plugin_string_dup(&permission_name, "inventory-gift-c:use");
  plugin_subtask_status_t status =
      pumpkin_plugin_context_method_context_register_command(ctx, command,
                                                             permission_name);
  plugin_string_free(&permission_name);
  pumpkin_plugin_context_context_drop_own(context);

  pumpkin_plugin_enchantments_result_void_string_t ok = {0};
  ok.is_err = false;

  /* Case A: finished immediately. */
  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    log_info("[inventory-gift-c] /giftapple is ready");
    return finish_load(ok);
  }

  /* Case B: not finished. Wait for the server to wake us up. */
  g_wait_set = plugin_waitable_set_new();
  plugin_waitable_join(PLUGIN_SUBTASK_HANDLE(status), g_wait_set);
  g_waiting = true;
  return PLUGIN_CALLBACK_CODE_WAIT(g_wait_set);
}

/* Called by the server when the async work from on_load finishes. */
static plugin_callback_code_t on_load_callback(plugin_event_t *event) {
  if (!g_waiting) {
    return PLUGIN_CALLBACK_CODE_EXIT;
  }
  g_waiting = false;

  /* Detach the finished subtask and clean up the wait set. */
  plugin_waitable_join(event->waitable, 0);
  plugin_subtask_drop(event->waitable);
  plugin_waitable_set_drop(g_wait_set);
  g_wait_set = 0;

  pumpkin_plugin_enchantments_result_void_string_t result = {0};
  if (PLUGIN_WAITABLE_STATE(event->code) == PLUGIN_WAITABLE_COMPLETED) {
    log_info("[inventory-gift-c] /giftapple is ready");
    result.is_err = false;
  } else {
    result.is_err = true;
    plugin_string_dup(&result.val.err, "command registration was cancelled");
  }
  return finish_load(result);
}

/* ---- 3. Metadata and registration ---- */

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "inventory-gift-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Example: a /giftapple command in C.",
  };
  return metadata;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_load_callback = on_load_callback,
    .handle_command = gift_command,
    .handle_command_callback = gift_callback,
}))
