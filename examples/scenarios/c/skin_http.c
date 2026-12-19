/*
 * Scenario 7 - Fetch and apply a player's Mojang skin (C)
 *
 * The same plugin as scenarios/cpp/skin_http.cpp, in C.
 *
 * On login (blocking PlayerLogin handler):
 *   - read <data folder>/<name>.skin if it exists and apply it
 *   - otherwise fetch the Mojang profile + session profile over wasi:http,
 *     save the cache file, then call SetSkin() and SetSkinParts()
 *
 * Commands:
 *   /skin             show texture state + skin part bitmask
 *   /skin reload      ignore cache, fetch from Mojang and re-apply
 *   /skin parts <n>   set skin part bitmask 0-127
 *
 * Because C has no coroutines, the HTTP work is driven by callbacks:
 *   - on_player_login() / the command handler start the request with
 *     http_request_start() and return its WAIT code
 *   - on_event_callback() / handle_command_callback() forward wait events to
 *     http_callback()
 *   - on_http_done() runs when a request finishes: after the first GET it
 *     starts the second GET; after the second GET it finishes the login or
 *     the /skin reload command.
 *
 * Permissions needed: fs.read.data, fs.write.data, http.outbound.
 * If you rename the plugin, also change the permission node "skin-http-c:use".
 *
 * Build: see examples/Makefile (target build/scenarios/c/skin_http.wasm)
 */
#include "pumpkin_api.h"
#include "../../common/http_c.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  PENDING_NONE = 0,
  PENDING_LOGIN,
  PENDING_CMD_RELOAD,
};

enum {
  CMD_SHOW = 1,
  CMD_RELOAD = 2,
  CMD_PARTS = 3,
};

static char g_data_folder[512];
static int g_pending_kind = PENDING_NONE;
static pumpkin_plugin_command_own_player_t g_pending_player;
static plugin_own_command_sender_t g_pending_sender;
static plugin_own_server_instance_t g_pending_server;
static char g_player_name[64];
static char g_uuid[128];

static void log_info(const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &text);
  plugin_string_free(&text);
}

/* Send a chat line back to whoever ran the command (does not consume sender). */
static void reply(plugin_own_command_sender_t sender, const char *message) {
  plugin_string_t message_str;
  plugin_string_dup(&message_str, message);
  pumpkin_plugin_text_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_text(&message_str);
  plugin_string_free(&message_str);
  pumpkin_plugin_command_method_command_sender_send_system_message(
      pumpkin_plugin_command_borrow_command_sender(sender), text);
}

static void end_command(plugin_own_command_sender_t sender,
                        plugin_own_server_instance_t server,
                        plugin_own_consumed_args_t args, int32_t code) {
  pumpkin_plugin_command_consumed_args_drop_own(args);
  pumpkin_plugin_command_command_sender_drop_own(sender);
  pumpkin_plugin_server_server_drop_own(server);
  plugin_result_s32_command_error_t done = {0};
  done.is_err = false;
  done.val.ok = code;
  exports_plugin_handle_command_return(done);
}

/* ---- Cache helpers ---- */

static void safe_name(const char *name, char *out, size_t cap) {
  size_t i = 0;
  for (; name[i] != '\0' && i + 1 < cap; ++i) {
    char c = name[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-') {
      out[i] = c;
    } else {
      out[i] = '_';
    }
  }
  out[i] = '\0';
  if (i == 0) {
    snprintf(out, cap, "player");
  }
}

static void cache_path(const char *name, char *out, size_t cap) {
  char safe[64];
  safe_name(name, safe, sizeof(safe));
  snprintf(out, cap, "%s/%s.skin", g_data_folder, safe);
}

static void strip_newline(char *text) {
  size_t n = strlen(text);
  while (n > 0 && (text[n - 1] == '\n' || text[n - 1] == '\r')) {
    text[--n] = '\0';
  }
}

/* Cache format: value on line 1, signature on line 2 (may be blank), parts
   number on line 3. */
static bool load_cache(const char *name, char *value, size_t value_cap,
                       char *signature, size_t signature_cap, int *parts) {
  char path[700];
  cache_path(name, path, sizeof(path));
  FILE *file = fopen(path, "r");
  if (file == NULL) {
    return false;
  }
  char v[4096];
  char s[4096];
  if (fgets(v, sizeof(v), file) == NULL ||
      fgets(s, sizeof(s), file) == NULL) {
    fclose(file);
    return false;
  }
  int p = 127;
  if (fscanf(file, "%d", &p) != 1) {
    p = 127;
  }
  fclose(file);
  strip_newline(v);
  strip_newline(s);
  if (v[0] == '\0') {
    return false;
  }
  if (p < 0 || p > 127) {
    p = 127;
  }
  snprintf(value, value_cap, "%s", v);
  snprintf(signature, signature_cap, "%s", s);
  *parts = p;
  return true;
}

static void save_cache(const char *name, const char *value,
                       const char *signature, int parts) {
  char path[700];
  cache_path(name, path, sizeof(path));
  FILE *file = fopen(path, "w");
  if (file == NULL) {
    log_info("[skin-http-c] could not write skin cache file");
    return;
  }
  fprintf(file, "%s\n%s\n%d\n", value, signature ? signature : "", parts);
  fclose(file);
}

/* ---- Skin helpers ---- */

static void apply_skin(pumpkin_plugin_player_own_player_t player, const char *value,
                       const char *signature, int parts) {
  pumpkin_plugin_player_player_skin_t skin = {0};
  plugin_string_dup(&skin.value, value);
  if (signature != NULL && signature[0] != '\0') {
    skin.signature.is_some = true;
    plugin_string_dup(&skin.signature.val, signature);
  } else {
    skin.signature.is_some = false;
  }

  pumpkin_plugin_player_borrow_player_t borrow =
      pumpkin_plugin_player_borrow_player(player);
  pumpkin_plugin_player_method_player_set_skin(borrow, &skin);
  plugin_string_free(&skin.value);
  if (skin.signature.is_some) {
    plugin_string_free(&skin.signature.val);
  }
  pumpkin_plugin_player_method_player_set_skin_parts(
      borrow, (pumpkin_plugin_player_skin_parts_t)(parts & 0x7f));
}

/* Finish whichever asynchronous operation is pending. */
static plugin_callback_code_t finish_pending(bool ok, const char *message) {
  int kind = g_pending_kind;
  g_pending_kind = PENDING_NONE;

  if (kind == PENDING_LOGIN) {
    if (!ok) {
      log_info(message);
    }
    pumpkin_plugin_player_player_drop_own(g_pending_player);
    exports_plugin_handle_event_return();
    return PLUGIN_CALLBACK_CODE_EXIT;
  }

  if (kind == PENDING_CMD_RELOAD) {
    reply(g_pending_sender, message);
    pumpkin_plugin_player_player_drop_own(g_pending_player);
    pumpkin_plugin_command_command_sender_drop_own(g_pending_sender);
    pumpkin_plugin_server_server_drop_own(g_pending_server);
    plugin_result_s32_command_error_t done = {0};
    done.is_err = false;
    done.val.ok = ok ? 1 : 0;
    exports_plugin_handle_command_return(done);
    return PLUGIN_CALLBACK_CODE_EXIT;
  }

  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* ---- HTTP state machine callbacks ---- */

static plugin_callback_code_t on_http_done(int status, const char *body,
                                           size_t len, void *user) {
  int stage = (int)(intptr_t)user;

  if (stage == 0) {
    /* Finished GET api.mojang.com/users/profiles/minecraft/<name> */
    if (status != 200) {
      return finish_pending(
          false, "[skin-http-c] Mojang profile lookup failed (offline or error)");
    }
    if (!json_find_string(body, len, "id", g_uuid, sizeof(g_uuid)) ||
        g_uuid[0] == '\0') {
      return finish_pending(false,
                            "[skin-http-c] profile JSON had no id");
    }
    char path[256];
    snprintf(path, sizeof(path),
             "/session/minecraft/profile/%s?unsigned=false", g_uuid);
    log_info("[skin-http-c] fetching session profile");
    return http_request_start(HTTP_GET, "sessionserver.mojang.com", path,
                              NULL, 0, NULL, 0, on_http_done,
                              (void *)(intptr_t)1);
  }

  /* stage == 1: finished GET sessionserver.mojang.com/session/... */
  if (status != 200) {
    return finish_pending(false,
                          "[skin-http-c] Mojang session profile failed (404/offline)");
  }
  char value[4096] = {0};
  char signature[4096] = {0};
  if (!json_find_string(body, len, "value", value, sizeof(value)) ||
      value[0] == '\0') {
    return finish_pending(false,
                          "[skin-http-c] session JSON had no texture value");
  }
  if (!json_find_string(body, len, "signature", signature,
                        sizeof(signature))) {
    signature[0] = '\0';
  }

  pumpkin_plugin_player_borrow_player_t borrow =
      pumpkin_plugin_player_borrow_player(g_pending_player);
  int parts =
      (int)pumpkin_plugin_player_method_player_get_skin_parts(borrow) & 0x7f;
  apply_skin(g_pending_player, value, signature, parts);
  save_cache(g_player_name, value, signature, parts);

  char message[256];
  if (g_pending_kind == PENDING_LOGIN) {
    snprintf(message, sizeof(message),
             "[skin-http-c] fetched and applied skin for %s (value=%zu bytes, "
             "signature=%s, parts=%d)",
             g_player_name, strlen(value),
             signature[0] != '\0' ? "yes" : "no", parts);
  } else {
    snprintf(message, sizeof(message),
             "Fetched and applied the Mojang skin for %s.", g_player_name);
  }
  return finish_pending(true, message);
}

static plugin_callback_code_t start_profile_fetch(const char *name) {
  char path[128];
  snprintf(path, sizeof(path), "/users/profiles/minecraft/%s", name);
  log_info("[skin-http-c] fetching Mojang profile");
  return http_request_start(HTTP_GET, "api.mojang.com", path, NULL, 0, NULL,
                            0, on_http_done, (void *)(intptr_t)0);
}

/* ---- Login event (blocking) ---- */

static plugin_callback_code_t on_player_login(uint32_t event_id,
                                              plugin_own_server_instance_t server,
                                              plugin_borrow_event_t event) {
  (void)event_id;
  pumpkin_plugin_event_player_login_event_t login = {0};
  if (!pumpkin_plugin_event_method_event_get_player_login(event, &login)) {
    pumpkin_plugin_server_server_drop_own(server);
    exports_plugin_handle_event_return();
    return PLUGIN_CALLBACK_CODE_EXIT;
  }

  plugin_string_t name_str = {0};
  pumpkin_plugin_player_method_player_get_name(
      pumpkin_plugin_player_borrow_player(login.player), &name_str);
  snprintf(g_player_name, sizeof(g_player_name), "%.*s", (int)name_str.len,
           (const char *)name_str.ptr);
  plugin_string_free(&name_str);

  /* We are not editing the event struct, so release its other handles. */
  pumpkin_plugin_text_text_component_drop_own(login.kick_message);
  pumpkin_plugin_server_server_drop_own(server);

  if (login.cancelled) {
    pumpkin_plugin_player_player_drop_own(login.player);
    exports_plugin_handle_event_return();
    return PLUGIN_CALLBACK_CODE_EXIT;
  }

  char value[4096];
  char signature[4096];
  int parts = 127;
  if (load_cache(g_player_name, value, sizeof(value), signature,
                 sizeof(signature), &parts)) {
    apply_skin(login.player, value, signature, parts);
    char message[200];
    snprintf(message, sizeof(message),
             "[skin-http-c] applied cached skin for %s (parts=%d)",
             g_player_name, parts);
    log_info(message);
    pumpkin_plugin_player_player_drop_own(login.player);
    exports_plugin_handle_event_return();
    return PLUGIN_CALLBACK_CODE_EXIT;
  }

  /* Cache miss: keep the player handle alive until the HTTP fetch finishes. */
  g_pending_kind = PENDING_LOGIN;
  g_pending_player = login.player;
  return start_profile_fetch(g_player_name);
}

static plugin_callback_code_t on_event_callback(plugin_event_t *event) {
  return http_callback(event);
}

/* ---- /skin command ---- */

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
  }
  pumpkin_plugin_command_arg_free(&value);
}

static int parse_mask(const char *text) {
  if (text == NULL || text[0] == '\0') {
    return -1;
  }
  int value = 0;
  for (size_t i = 0; text[i] != '\0'; ++i) {
    if (text[i] < '0' || text[i] > '9') {
      return -1;
    }
    value = value * 10 + (text[i] - '0');
    if (value > 127) {
      return -1;
    }
  }
  return value;
}

static plugin_callback_code_t handle_skin_command(
    uint32_t command_id, plugin_own_command_sender_t sender,
    plugin_own_server_instance_t server, plugin_own_consumed_args_t args) {
  pumpkin_plugin_command_own_player_t player = {0};
  bool is_player = pumpkin_plugin_command_method_command_sender_as_player(
      pumpkin_plugin_command_borrow_command_sender(sender), &player);

  char buf[512];

  if (command_id == CMD_SHOW) {
    if (!is_player) {
      reply(sender, "Only a player can use /skin.");
      end_command(sender, server, args, 0);
      return PLUGIN_CALLBACK_CODE_EXIT;
    }
    pumpkin_plugin_player_borrow_player_t borrow =
        pumpkin_plugin_player_borrow_player(player);

    plugin_string_t name_str = {0};
    pumpkin_plugin_player_method_player_get_name(borrow, &name_str);
    pumpkin_plugin_player_player_skin_t skin = {0};
    bool has_skin = pumpkin_plugin_player_method_player_get_skin(borrow, &skin);
    int parts = (int)pumpkin_plugin_player_method_player_get_skin_parts(borrow);

    if (has_skin) {
      snprintf(buf, sizeof(buf),
               "Skin for %.*s: textures set (%zu base64 chars, signature %s); "
               "parts mask = %d",
               (int)name_str.len, (const char *)name_str.ptr, skin.value.len,
               skin.signature.is_some ? "present" : "missing", parts);
    } else {
      snprintf(buf, sizeof(buf),
               "Skin for %.*s: no textures on this profile; parts mask = %d",
               (int)name_str.len, (const char *)name_str.ptr, parts);
    }
    plugin_string_free(&name_str);
    if (has_skin) {
      plugin_string_free(&skin.value);
      if (skin.signature.is_some) {
        plugin_string_free(&skin.signature.val);
      }
    }
    reply(sender, buf);
    pumpkin_plugin_player_player_drop_own(player);
    end_command(sender, server, args, 1);
    return PLUGIN_CALLBACK_CODE_EXIT;
  }

  if (command_id == CMD_PARTS) {
    char mask_text[32];
    read_text_arg(args, "mask", mask_text, sizeof(mask_text));
    int mask = parse_mask(mask_text);
    if (!is_player) {
      reply(sender, "Only a player can use /skin parts.");
      end_command(sender, server, args, 0);
      return PLUGIN_CALLBACK_CODE_EXIT;
    }
    if (mask < 0) {
      reply(sender,
            "Usage: /skin parts <0-127> (1 cape, 2 jacket, 4 left sleeve, "
            "8 right sleeve, 16 left leg, 32 right leg, 64 hat).");
      pumpkin_plugin_player_player_drop_own(player);
      end_command(sender, server, args, 0);
      return PLUGIN_CALLBACK_CODE_EXIT;
    }

    pumpkin_plugin_player_borrow_player_t borrow =
        pumpkin_plugin_player_borrow_player(player);
    pumpkin_plugin_player_method_player_set_skin_parts(
        borrow, (pumpkin_plugin_player_skin_parts_t)mask);

    plugin_string_t name_str = {0};
    pumpkin_plugin_player_method_player_get_name(borrow, &name_str);
    char name[64];
    snprintf(name, sizeof(name), "%.*s", (int)name_str.len,
             (const char *)name_str.ptr);
    plugin_string_free(&name_str);

    /* Update the part mask in the cache file if we already cached a skin. */
    char value[4096];
    char signature[4096];
    int old_parts = 0;
    if (load_cache(name, value, sizeof(value), signature, sizeof(signature),
                   &old_parts)) {
      save_cache(name, value, signature, mask);
    }

    snprintf(buf, sizeof(buf), "Skin parts mask set to %d.", mask);
    reply(sender, buf);
    pumpkin_plugin_player_player_drop_own(player);
    end_command(sender, server, args, 1);
    return PLUGIN_CALLBACK_CODE_EXIT;
  }

  if (command_id == CMD_RELOAD) {
    if (!is_player) {
      reply(sender, "Only a player can use /skin reload.");
      end_command(sender, server, args, 0);
      return PLUGIN_CALLBACK_CODE_EXIT;
    }
    pumpkin_plugin_player_borrow_player_t borrow =
        pumpkin_plugin_player_borrow_player(player);
    plugin_string_t name_str = {0};
    pumpkin_plugin_player_method_player_get_name(borrow, &name_str);
    snprintf(g_player_name, sizeof(g_player_name), "%.*s", (int)name_str.len,
             (const char *)name_str.ptr);
    plugin_string_free(&name_str);

    /* Args are no longer needed; sender/server/player stay alive while we
       wait for the HTTP request. */
    pumpkin_plugin_command_consumed_args_drop_own(args);
    g_pending_kind = PENDING_CMD_RELOAD;
    g_pending_player = player;
    g_pending_sender = sender;
    g_pending_server = server;
    return start_profile_fetch(g_player_name);
  }

  reply(sender, "Unknown /skin subcommand.");
  if (is_player) {
    pumpkin_plugin_player_player_drop_own(player);
  }
  end_command(sender, server, args, 0);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static plugin_callback_code_t handle_command_callback(plugin_event_t *event) {
  return http_callback(event);
}

/* ---- Wiring it up ---- */

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  static const char *permissions[] = {
      "fs.read.data", "fs.write.data", "http.outbound"};
  pumpkin_metadata_t metadata = {
      .name = "skin-http-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description =
          "Scenario: fetch Mojang skins over wasi:http and apply them (C).",
      .permissions = permissions,
      .permissions_count = 3,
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
static plugin_own_context_t g_load_context = {0};

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  plugin_string_t folder = {0};
  pumpkin_plugin_context_method_context_get_data_folder(ctx, &folder);
  snprintf(g_data_folder, sizeof(g_data_folder), "%.*s", (int)folder.len,
           (const char *)folder.ptr);
  plugin_string_free(&folder);

  /* Permission node must start with the plugin's metadata name. */
  pumpkin_plugin_context_permission_t permission = {0};
  plugin_string_dup(&permission.node, "skin-http-c:use");
  plugin_string_dup(&permission.description, "Allows using /skin");
  permission.default_.tag = PUMPKIN_PLUGIN_PERMISSION_PERMISSION_DEFAULT_ALLOW;
  plugin_string_t permission_error = {0};
  if (!pumpkin_plugin_context_method_context_register_permission(
          ctx, &permission, &permission_error)) {
    plugin_string_free(&permission_error);
    pumpkin_plugin_context_context_drop_own(context);
    return finish_load(false, "could not register permission skin-http-c:use");
  }

  /* /skin, /skin reload, /skin parts <mask> */
  plugin_string_t command_name;
  plugin_string_dup(&command_name, "skin");
  plugin_list_string_t names = {.ptr = &command_name, .len = 1};
  plugin_string_t command_description;
  plugin_string_dup(&command_description, "Inspect or change your skin");
  pumpkin_plugin_context_own_command_t command =
      pumpkin_plugin_command_constructor_command(&names, &command_description);
  plugin_string_free(&command_name);
  plugin_string_free(&command_description);

  pumpkin_plugin_command_method_command_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command(command), CMD_SHOW);

  /* /skin reload */
  plugin_string_t reload_name;
  plugin_string_dup(&reload_name, "reload");
  pumpkin_plugin_command_own_command_node_t reload_node =
      pumpkin_plugin_command_static_command_node_literal(&reload_name);
  plugin_string_free(&reload_name);
  pumpkin_plugin_command_method_command_node_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command_node(reload_node), CMD_RELOAD);
  pumpkin_plugin_command_method_command_then(
      pumpkin_plugin_command_borrow_command(command), reload_node);

  /* /skin parts <mask> */
  plugin_string_t parts_name;
  plugin_string_dup(&parts_name, "parts");
  pumpkin_plugin_command_own_command_node_t parts_node =
      pumpkin_plugin_command_static_command_node_literal(&parts_name);
  plugin_string_free(&parts_name);

  plugin_string_t mask_name;
  plugin_string_dup(&mask_name, "mask");
  pumpkin_plugin_command_argument_type_t mask_type = {0};
  mask_type.tag = PUMPKIN_PLUGIN_COMMAND_ARGUMENT_TYPE_STRING;
  mask_type.val.string = PUMPKIN_PLUGIN_COMMAND_STRING_TYPE_SINGLE_WORD;
  pumpkin_plugin_command_own_command_node_t mask_node =
      pumpkin_plugin_command_static_command_node_argument(&mask_name,
                                                          &mask_type);
  plugin_string_free(&mask_name);
  pumpkin_plugin_command_method_command_node_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command_node(mask_node), CMD_PARTS);
  pumpkin_plugin_command_method_command_node_then(
      pumpkin_plugin_command_borrow_command_node(parts_node), mask_node);
  pumpkin_plugin_command_method_command_then(
      pumpkin_plugin_command_borrow_command(command), parts_node);

  plugin_string_t permission_name;
  plugin_string_dup(&permission_name, "skin-http-c:use");
  plugin_subtask_status_t status =
      pumpkin_plugin_context_method_context_register_command(ctx, command,
                                                             permission_name);
  plugin_string_free(&permission_name);

  /* blocking = true: the server waits for this handler before admitting the
     player, so our HTTP fetch + SetSkin happen before the player joins. */
  pumpkin_plugin_context_method_context_register_event(
      ctx, (uint32_t)(uintptr_t)&on_player_login,
      PUMPKIN_PLUGIN_EVENT_EVENT_TYPE_PLAYER_LOGIN,
      PUMPKIN_PLUGIN_EVENT_EVENT_PRIORITY_NORMAL, true);

  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    pumpkin_plugin_context_context_drop_own(context);
    log_info("[skin-http-c] ready (/skin, /skin reload, /skin parts <n>)");
    return finish_load(true, NULL);
  }

  /* Registration is async: keep context + wait for the subtask. */
  g_load_context = context;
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
  pumpkin_plugin_context_context_drop_own(g_load_context);

  plugin_waitable_join(event->waitable, 0);
  plugin_subtask_drop(event->waitable);
  plugin_waitable_set_drop(g_load_wait_set);
  g_load_wait_set = 0;

  if (PLUGIN_WAITABLE_STATE(event->code) != PLUGIN_WAITABLE_COMPLETED) {
    return finish_load(false, "command registration was cancelled");
  }
  log_info("[skin-http-c] ready (/skin, /skin reload, /skin parts <n>)");
  return finish_load(true, NULL);
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_load_callback = on_load_callback,
    .handle_event = on_player_login,
    .handle_event_callback = on_event_callback,
    .handle_command = handle_skin_command,
    .handle_command_callback = handle_command_callback,
}))
