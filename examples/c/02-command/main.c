/*
 * 02 - Slash command (C)
 *
 * Adds a "/hello <name>" command that replies to whoever ran it.
 *
 * In C this example is longer than the C++ one, because registering a command
 * is an "async" call: the server may finish it later, and C has no co_await.
 * We therefore do half the work in on_load and the other half in
 * on_load_callback. The pattern works for any async call; see the comments.
 *
 * Build with wasi-sdk 34:
 *   wasm32-wasip3-clang -Oz -I$PUMPKIN_API_DIR/include \
 *       $PUMPKIN_API_DIR/lib/libpumpkin-api.a main.c \
 *       -o command-c.wasm -mexec-model=reactor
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

/* ---- 1. The command handler: runs when someone types /hello <name> ---- */

static plugin_callback_code_t hello_command(uint32_t command_id,
                                            plugin_own_command_sender_t sender,
                                            plugin_own_server_instance_t server,
                                            plugin_own_consumed_args_t args) {
  (void)command_id;

  /* Read the "name" argument the player typed. */
  plugin_string_t key;
  plugin_string_dup(&key, "name");
  pumpkin_plugin_command_arg_t value;
  memset(&value, 0, sizeof(value));
  pumpkin_plugin_command_method_consumed_args_get_value(
      pumpkin_plugin_command_borrow_consumed_args(args), &key, &value);
  plugin_string_free(&key);

  char reply[160];
  if (value.tag == PUMPKIN_PLUGIN_COMMAND_ARG_SIMPLE) {
    snprintf(reply, sizeof(reply), "Hello, %.*s!",
             (int)value.val.simple.len, (const char *)value.val.simple.ptr);
  } else {
    snprintf(reply, sizeof(reply), "Hello, world!");
  }
  /* value owns its string, so free it when done. */
  pumpkin_plugin_command_arg_free(&value);

  /* Build a text component and send it back to the sender. */
  plugin_string_t reply_text;
  plugin_string_dup(&reply_text, reply);
  pumpkin_plugin_text_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_text(&reply_text);
  plugin_string_free(&reply_text);
  pumpkin_plugin_command_method_command_sender_send_system_message(
      pumpkin_plugin_command_borrow_command_sender(sender), text);

  /* Handles we were given as "own" must be dropped when we are done. */
  pumpkin_plugin_command_command_sender_drop_own(sender);
  pumpkin_plugin_server_server_drop_own(server);
  pumpkin_plugin_command_consumed_args_drop_own(args);

  /* Commands must report an int result (1 = ran fine). */
  plugin_result_s32_command_error_t result = {0};
  result.is_err = false;
  result.val.ok = 1;
  exports_plugin_handle_command_return(result);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* ---- 2. Registering the permission and the command in on_load ---- */

static plugin_waitable_set_t g_wait_set = 0;
static bool g_waiting = false;

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  /* Permission node "hello-c:use" (must start with "<plugin name>:"),
     granted to everyone by default. */
  pumpkin_plugin_context_permission_t permission = {0};
  plugin_string_dup(&permission.node, "hello-c:use");
  plugin_string_dup(&permission.description, "Allows using /hello");
  permission.default_.tag = PUMPKIN_PLUGIN_PERMISSION_PERMISSION_DEFAULT_ALLOW;
  plugin_string_t permission_error = {0};
  if (!pumpkin_plugin_context_method_context_register_permission(
          ctx, &permission, &permission_error)) {
    plugin_string_free(&permission_error);
    pumpkin_plugin_context_context_drop_own(context);
    pumpkin_plugin_enchantments_result_void_string_t failed = {0};
    failed.is_err = true;
    plugin_string_dup(&failed.val.err, "could not register permission hello:use");
    return finish_load(failed);
  }

  /* "/hello <name>" - one required argument that may contain spaces. */
  plugin_string_t command_name;
  plugin_string_dup(&command_name, "hello");
  plugin_list_string_t names = {.ptr = &command_name, .len = 1};
  plugin_string_t command_description;
  plugin_string_dup(&command_description, "Greet someone");
  pumpkin_plugin_context_own_command_t command =
      pumpkin_plugin_command_constructor_command(&names, &command_description);
  plugin_string_free(&command_name);
  plugin_string_free(&command_description);

  plugin_string_t argument_name;
  plugin_string_dup(&argument_name, "name");
  pumpkin_plugin_command_argument_type_t argument_type = {0};
  argument_type.tag = PUMPKIN_PLUGIN_COMMAND_ARGUMENT_TYPE_STRING;
  argument_type.val.string = PUMPKIN_PLUGIN_COMMAND_STRING_TYPE_QUOTABLE;
  pumpkin_plugin_command_own_command_node_t node =
      pumpkin_plugin_command_static_command_node_argument(&argument_name,
                                                          &argument_type);
  plugin_string_free(&argument_name);

  /* Attach our C function to the node, then the node to the command. */
  pumpkin_plugin_command_method_command_node_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command_node(node),
      (uint32_t)(uintptr_t)&hello_command);
  pumpkin_plugin_command_method_command_then(
      pumpkin_plugin_command_borrow_command(command), node);

  /* Register it. The result may arrive now or later. */
  plugin_string_t permission_name;
  plugin_string_dup(&permission_name, "hello-c:use");
  plugin_subtask_status_t status =
      pumpkin_plugin_context_method_context_register_command(ctx, command,
                                                             permission_name);
  plugin_string_free(&permission_name);
  pumpkin_plugin_context_context_drop_own(context);

  pumpkin_plugin_enchantments_result_void_string_t ok = {0};
  ok.is_err = false;

  /* Case A: finished immediately. */
  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    log_info("[hello-c] /hello is ready");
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
    log_info("[hello-c] /hello is ready");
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
      .name = "hello-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Example: a /hello <name> command in C.",
  };
  return metadata;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_load_callback = on_load_callback,
    .handle_command = hello_command,
}))
