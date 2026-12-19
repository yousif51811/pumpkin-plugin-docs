/*
 * Scenario 5 - Two plugins talking over IPC (C)
 *
 * The same plugin as scenarios/cpp/ipc_ping.cpp, in C.
 *
 *   - Incoming messages: on_ipc (handle_ipc_message) replies "pong from ...".
 *   - Outgoing messages: the "/ipc <plugin> <message>" command. Sending an
 *     IPC message is async, so the command starts it, and if the answer is
 *     not ready yet, ipc_command_callback finishes the command later.
 *
 * Try it:
 *   1. Build this plugin and copy it twice into plugins/.
 *   2. Keep one copy as "ipc-echo-c". In the other copy, change the metadata
 *      name to "ipc-sender-c" AND change the permission node "ipc-echo-c:use"
 *      to "ipc-sender-c:use" (the server requires a permission node to start
 *      with the plugin's own metadata name).
 *   3. In game run:  /ipc ipc-echo-c hello there
 *      Chat shows:   Reply from ipc-echo-c: pong from ipc-sender-c: hello there
 *
 * Build: see examples/Makefile (target build/scenarios/c/ipc_ping.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void log_info(const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &text);
  plugin_string_free(&text);
}

/* ---- 1. Answering other plugins ---- */

/* Runs when ANOTHER plugin sends us a message. Return the reply bytes. */
static plugin_callback_code_t on_ipc(plugin_plugin_id_t *sender,
                                     plugin_ipc_message_t *message) {
  static const char prefix[] = "pong from ";
  const size_t prefix_len = sizeof(prefix) - 1;
  const size_t total = prefix_len + message->len;

  plugin_result_ipc_message_string_t reply = {0};
  reply.is_err = false;
  reply.val.ok.ptr = (uint8_t *)malloc(total > 0 ? total : 1);
  if (reply.val.ok.ptr == NULL) {
    reply.is_err = true;
    plugin_string_dup(&reply.val.err, "out of memory");
  } else {
    memcpy(reply.val.ok.ptr, prefix, prefix_len);
    if (message->len > 0) {
      memcpy(reply.val.ok.ptr + prefix_len, message->ptr, message->len);
    }
    reply.val.ok.len = total;
  }

  /* The server gave us sender and message; release them when done. */
  plugin_string_free(sender);
  plugin_ipc_message_free(message);

  exports_plugin_handle_ipc_message_return(reply);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* ---- 2. Sending a message to another plugin ---- */

static void reply_to_sender(plugin_own_command_sender_t sender, const char *answer) {
  plugin_string_t answer_str;
  plugin_string_dup(&answer_str, answer);
  pumpkin_plugin_text_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_text(&answer_str);
  plugin_string_free(&answer_str);
  pumpkin_plugin_command_method_command_sender_send_system_message(
      pumpkin_plugin_command_borrow_command_sender(sender), text);
}

/* Saved while we wait for another plugin to answer. */
static plugin_waitable_set_t g_wait_set = 0;
static bool g_waiting = false;
static pumpkin_plugin_ipc_result_result_ipc_message_string_void_t g_result = {0};
static plugin_own_command_sender_t g_pending_sender = {0};
static plugin_own_server_instance_t g_pending_server = {0};
static char g_pending_target[128];

/* Turn a finished IPC call into a chat answer, then end the command. */
static plugin_result_s32_command_error_t finish_ipc_command(
    plugin_own_command_sender_t sender, plugin_own_server_instance_t server,
    const char *target,
    pumpkin_plugin_ipc_result_result_ipc_message_string_void_t *result) {
  char answer[512];
  if (result->is_err) {
    snprintf(answer, sizeof(answer),
             "No plugin named \"%s\" is loaded (or it is this plugin).", target);
  } else if (result->val.ok.is_err) {
    snprintf(answer, sizeof(answer), "The plugin answered with an error: %.*s",
             (int)result->val.ok.val.err.len,
             (const char *)result->val.ok.val.err.ptr);
    plugin_string_free(&result->val.ok.val.err);
  } else {
    snprintf(answer, sizeof(answer), "Reply from %s: %.*s", target,
             (int)result->val.ok.val.ok.len,
             (const char *)result->val.ok.val.ok.ptr);
    plugin_ipc_message_free(&result->val.ok.val.ok);
  }
  reply_to_sender(sender, answer);

  pumpkin_plugin_command_command_sender_drop_own(sender);
  pumpkin_plugin_server_server_drop_own(server);

  plugin_result_s32_command_error_t done = {0};
  done.is_err = false;
  done.val.ok = 1;
  return done;
}

/* Read a text argument ("plugin" or "message") into out. */
static void read_text_arg(plugin_own_consumed_args_t args, const char *key_name,
                          char *out, size_t out_size) {
  plugin_string_t key;
  plugin_string_dup(&key, key_name);
  pumpkin_plugin_command_arg_t value;
  memset(&value, 0, sizeof(value));
  pumpkin_plugin_command_method_consumed_args_get_value(
      pumpkin_plugin_command_borrow_consumed_args(args), &key, &value);
  plugin_string_free(&key);

  out[0] = '\0';
  if (value.tag == PUMPKIN_PLUGIN_COMMAND_ARG_SIMPLE) {
    snprintf(out, out_size, "%.*s", (int)value.val.simple.len,
             (const char *)value.val.simple.ptr);
  } else if (value.tag == PUMPKIN_PLUGIN_COMMAND_ARG_MSG) {
    snprintf(out, out_size, "%.*s", (int)value.val.msg.len,
             (const char *)value.val.msg.ptr);
  }
  pumpkin_plugin_command_arg_free(&value);
}

/* Runs when someone types /ipc <plugin> <message...>. */
static plugin_callback_code_t ipc_command(uint32_t command_id,
                                          plugin_own_command_sender_t sender,
                                          plugin_own_server_instance_t server,
                                          plugin_own_consumed_args_t args) {
  (void)command_id;

  char target[128];
  char text[320];
  read_text_arg(args, "plugin", target, sizeof(target));
  read_text_arg(args, "message", text, sizeof(text));
  pumpkin_plugin_command_consumed_args_drop_own(args);

  /* Copy the message into bytes. */
  pumpkin_plugin_ipc_ipc_message_t payload = {0};
  payload.len = strlen(text);
  payload.ptr = (uint8_t *)malloc(payload.len > 0 ? payload.len : 1);
  if (payload.ptr != NULL) {
    memcpy(payload.ptr, text, payload.len);
  }

  /* Start the async IPC call. Its answer lands in g_result when finished. */
  plugin_string_t recipient;
  plugin_string_dup(&recipient, target);
  memset(&g_result, 0, sizeof(g_result));
  plugin_subtask_status_t status =
      pumpkin_plugin_ipc_send_ipc_message(recipient, payload, &g_result);
  plugin_string_free(&recipient);
  free(payload.ptr);

  /* Case A: the other plugin answered right away. */
  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    plugin_result_s32_command_error_t done =
        finish_ipc_command(sender, server, target, &g_result);
    exports_plugin_handle_command_return(done);
    return PLUGIN_CALLBACK_CODE_EXIT;
  }

  /* Case B: still waiting. Remember everything and return WAIT. */
  snprintf(g_pending_target, sizeof(g_pending_target), "%s", target);
  g_pending_sender = sender;
  g_pending_server = server;
  g_wait_set = plugin_waitable_set_new();
  plugin_waitable_join(PLUGIN_SUBTASK_HANDLE(status), g_wait_set);
  g_waiting = true;
  return PLUGIN_CALLBACK_CODE_WAIT(g_wait_set);
}

/* Called by the server when the IPC call from ipc_command has finished. */
static plugin_callback_code_t ipc_command_callback(plugin_event_t *event) {
  if (!g_waiting) {
    return PLUGIN_CALLBACK_CODE_EXIT;
  }
  g_waiting = false;

  plugin_waitable_join(event->waitable, 0);
  plugin_subtask_drop(event->waitable);
  plugin_waitable_set_drop(g_wait_set);
  g_wait_set = 0;

  plugin_result_s32_command_error_t done = {0};
  if (PLUGIN_WAITABLE_STATE(event->code) == PLUGIN_WAITABLE_COMPLETED) {
    done = finish_ipc_command(g_pending_sender, g_pending_server,
                              g_pending_target, &g_result);
  } else {
    reply_to_sender(g_pending_sender, "The IPC call was cancelled.");
    pumpkin_plugin_command_command_sender_drop_own(g_pending_sender);
    pumpkin_plugin_server_server_drop_own(g_pending_server);
    done.is_err = false;
    done.val.ok = 0;
  }

  exports_plugin_handle_command_return(done);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* ---- 3. Wiring it up ---- */

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "ipc-echo-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Scenario: send IPC messages and answer them (C).",
  };
  return metadata;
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

static plugin_waitable_set_t g_load_wait_set = 0;
static bool g_load_waiting = false;

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  /* Permission node "ipc-echo-c:use". It must start with the plugin's
     metadata name, so if you rename the plugin, rename this too. */
  pumpkin_plugin_context_permission_t permission = {0};
  plugin_string_dup(&permission.node, "ipc-echo-c:use");
  plugin_string_dup(&permission.description, "Allows using /ipc");
  permission.default_.tag = PUMPKIN_PLUGIN_PERMISSION_PERMISSION_DEFAULT_ALLOW;
  plugin_string_t permission_error = {0};
  if (!pumpkin_plugin_context_method_context_register_permission(
          ctx, &permission, &permission_error)) {
    plugin_string_free(&permission_error);
    pumpkin_plugin_context_context_drop_own(context);
    return finish_load(false, "could not register permission ipc:use");
  }

  /* /ipc <plugin> <message...> */
  plugin_string_t command_name;
  plugin_string_dup(&command_name, "ipc");
  plugin_list_string_t names = {.ptr = &command_name, .len = 1};
  plugin_string_t command_description;
  plugin_string_dup(&command_description, "Send an IPC message to another plugin");
  pumpkin_plugin_context_own_command_t command =
      pumpkin_plugin_command_constructor_command(&names, &command_description);
  plugin_string_free(&command_name);
  plugin_string_free(&command_description);

  /* <plugin> : one word */
  plugin_string_t plugin_arg_name;
  plugin_string_dup(&plugin_arg_name, "plugin");
  pumpkin_plugin_command_argument_type_t word_type = {0};
  word_type.tag = PUMPKIN_PLUGIN_COMMAND_ARGUMENT_TYPE_STRING;
  word_type.val.string = PUMPKIN_PLUGIN_COMMAND_STRING_TYPE_SINGLE_WORD;
  pumpkin_plugin_command_own_command_node_t plugin_node =
      pumpkin_plugin_command_static_command_node_argument(&plugin_arg_name,
                                                          &word_type);
  plugin_string_free(&plugin_arg_name);

  /* <message...> : the rest of the line */
  plugin_string_t message_arg_name;
  plugin_string_dup(&message_arg_name, "message");
  pumpkin_plugin_command_argument_type_t text_type = {0};
  text_type.tag = PUMPKIN_PLUGIN_COMMAND_ARGUMENT_TYPE_STRING;
  text_type.val.string = PUMPKIN_PLUGIN_COMMAND_STRING_TYPE_GREEDY;
  pumpkin_plugin_command_own_command_node_t message_node =
      pumpkin_plugin_command_static_command_node_argument(&message_arg_name,
                                                          &text_type);
  plugin_string_free(&message_arg_name);

  /* message_node runs our handler; it hangs off plugin_node, which hangs off
     the root command. */
  pumpkin_plugin_command_method_command_node_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command_node(message_node),
      (uint32_t)(uintptr_t)&ipc_command);
  pumpkin_plugin_command_method_command_node_then(
      pumpkin_plugin_command_borrow_command_node(plugin_node), message_node);
  pumpkin_plugin_command_method_command_then(
      pumpkin_plugin_command_borrow_command(command), plugin_node);

  plugin_string_t permission_name;
  plugin_string_dup(&permission_name, "ipc-echo-c:use");
  plugin_subtask_status_t status =
      pumpkin_plugin_context_method_context_register_command(ctx, command,
                                                             permission_name);
  plugin_string_free(&permission_name);
  pumpkin_plugin_context_context_drop_own(context);

  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    log_info("[ipc-echo-c] /ipc is ready");
    return finish_load(true, NULL);
  }

  g_load_wait_set = plugin_waitable_set_new();
  plugin_waitable_join(PLUGIN_SUBTASK_HANDLE(status), g_load_wait_set);
  g_load_waiting = true;
  return PLUGIN_CALLBACK_CODE_WAIT(g_load_wait_set);
}

static plugin_callback_code_t on_load_callback(plugin_event_t *event) {
  if (!g_load_waiting) {
    return PLUGIN_CALLBACK_CODE_EXIT;
  }
  g_load_waiting = false;

  plugin_waitable_join(event->waitable, 0);
  plugin_subtask_drop(event->waitable);
  plugin_waitable_set_drop(g_load_wait_set);
  g_load_wait_set = 0;

  if (PLUGIN_WAITABLE_STATE(event->code) != PLUGIN_WAITABLE_COMPLETED) {
    return finish_load(false, "command registration was cancelled");
  }
  log_info("[ipc-echo-c] /ipc is ready");
  return finish_load(true, NULL);
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_load_callback = on_load_callback,
    .handle_command = ipc_command,
    .handle_command_callback = ipc_command_callback,
    .handle_ipc_message = on_ipc,
}))
