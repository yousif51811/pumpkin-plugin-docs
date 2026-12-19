/*
 * Scenario 11 - Player info panel (/panel) (C)
 *
 * The same plugin as scenarios/cpp/player_panel.cpp, in C.
 *
 *   /panel         print name, UUID, game mode, health/food/XP, ping,
 *                  position, world, flags and skin parts mask
 *   /panel fly     toggle flying
 *   /panel heal    restore health to max health
 *
 * Build: see examples/Makefile (target build/scenarios/c/player_panel.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
  CMD_SHOW = 1,
  CMD_FLY = 2,
  CMD_HEAL = 3,
};

static void log_info(const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &text);
  plugin_string_free(&text);
}

static void reply(pumpkin_plugin_command_own_command_sender_t sender,
                  const char *message) {
  plugin_string_t str;
  plugin_string_dup(&str, message);
  pumpkin_plugin_command_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_text(&str);
  plugin_string_free(&str);
  pumpkin_plugin_command_method_command_sender_send_system_message(
      pumpkin_plugin_command_borrow_command_sender(sender), text);
}

static const char *gamemode_name(pumpkin_plugin_player_game_mode_t mode) {
  switch (mode) {
  case PUMPKIN_PLUGIN_COMMON_GAME_MODE_SURVIVAL:
    return "survival";
  case PUMPKIN_PLUGIN_COMMON_GAME_MODE_CREATIVE:
    return "creative";
  case PUMPKIN_PLUGIN_COMMON_GAME_MODE_ADVENTURE:
    return "adventure";
  case PUMPKIN_PLUGIN_COMMON_GAME_MODE_SPECTATOR:
    return "spectator";
  default:
    return "unknown";
  }
}

/* Format the 128-bit UUID as xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx. */
static void format_uuid(pumpkin_plugin_player_uuid_t id, char *out, size_t cap) {
  unsigned long long high = (unsigned long long)id.high;
  unsigned long long low = (unsigned long long)id.low;
  snprintf(out, cap, "%08x-%04x-%04x-%04x-%012llx",
           (unsigned)(high >> 32), (unsigned)((high >> 16) & 0xffff),
           (unsigned)(high & 0xffff), (unsigned)((low >> 48) & 0xffff),
           (unsigned long long)(low & 0xffffffffffffULL));
}

static plugin_callback_code_t handle_panel_command(
    uint32_t command_id,
    pumpkin_plugin_command_own_command_sender_t sender,
    pumpkin_plugin_server_own_server_t server,
    pumpkin_plugin_command_own_consumed_args_t args) {
  pumpkin_plugin_server_server_drop_own(server);

  pumpkin_plugin_command_own_player_t player = {0};
  bool is_player = pumpkin_plugin_command_method_command_sender_as_player(
      pumpkin_plugin_command_borrow_command_sender(sender), &player);

  plugin_result_s32_command_error_t done = {0};
  done.is_err = false;
  done.val.ok = 0;

  if (!is_player) {
    reply(sender, "Only a player can use /panel.");
    goto finish;
  }

  pumpkin_plugin_player_borrow_player_t borrow =
      pumpkin_plugin_player_borrow_player(player);
  char buf[400];

  if (command_id == CMD_FLY) {
    bool flying = pumpkin_plugin_player_method_player_is_flying(borrow);
    pumpkin_plugin_player_method_player_set_flying(borrow, !flying);
    reply(sender, flying ? "Flying disabled." : "Flying enabled.");
    done.val.ok = 1;
    goto finish_player;
  }

  if (command_id == CMD_HEAL) {
    float max_health = pumpkin_plugin_player_method_player_get_max_health(borrow);
    pumpkin_plugin_player_method_player_set_health(borrow, max_health);
    snprintf(buf, sizeof(buf), "Health restored to %.1f.", max_health);
    reply(sender, buf);
    done.val.ok = 1;
    goto finish_player;
  }

  /* CMD_SHOW: gather a lot of getters. */
  plugin_string_t name = {0};
  plugin_string_t locale = {0};
  plugin_string_t id_str = {0};
  pumpkin_plugin_player_uuid_t uuid = {0};
  pumpkin_plugin_player_method_player_get_name(borrow, &name);
  pumpkin_plugin_player_method_player_get_locale(borrow, &locale);
  pumpkin_plugin_player_method_player_get_id(borrow, &uuid);
  plugin_string_dup(&id_str, "");
  {
    char uuid_buf[48];
    format_uuid(uuid, uuid_buf, sizeof(uuid_buf));
    plugin_string_free(&id_str);
    plugin_string_dup(&id_str, uuid_buf);
  }

  snprintf(buf, sizeof(buf), "Panel for %.*s (%.*s)", (int)name.len,
           (const char *)name.ptr, (int)id_str.len, (const char *)id_str.ptr);
  reply(sender, buf);

  snprintf(buf, sizeof(buf), "Game mode: %s | permission level: %d",
           gamemode_name(
               pumpkin_plugin_player_method_player_get_gamemode(borrow)),
           (int)pumpkin_plugin_player_method_player_get_permission_level(borrow));
  reply(sender, buf);

  snprintf(buf, sizeof(buf), "Health: %.1f / %.1f | food: %u | XP level: %d",
           pumpkin_plugin_player_method_player_get_health(borrow),
           pumpkin_plugin_player_method_player_get_max_health(borrow),
           (unsigned)pumpkin_plugin_player_method_player_get_food_level(borrow),
           (int)pumpkin_plugin_player_method_player_get_experience_level(borrow));
  reply(sender, buf);

  snprintf(buf, sizeof(buf), "XP progress: %.0f%% | ping: %u ms | locale: %.*s",
           pumpkin_plugin_player_method_player_get_experience_progress(borrow) *
               100.0f,
           pumpkin_plugin_player_method_player_get_ping(borrow),
           (int)locale.len, (const char *)locale.ptr);
  reply(sender, buf);

  pumpkin_plugin_player_position_t pos = {0};
  pumpkin_plugin_player_method_player_get_position(borrow, &pos);
  snprintf(buf, sizeof(buf),
           "Position: %.2f, %.2f, %.2f | yaw %.1f pitch %.1f", pos.f0, pos.f1,
           pos.f2,
           (double)pumpkin_plugin_player_method_player_get_yaw(borrow),
           (double)pumpkin_plugin_player_method_player_get_pitch(borrow));
  reply(sender, buf);

  pumpkin_plugin_player_own_world_t world =
      pumpkin_plugin_player_method_player_get_world(borrow);
  pumpkin_plugin_world_borrow_world_t wborrow =
      pumpkin_plugin_world_borrow_world(world);
  plugin_string_t world_name = {0};
  plugin_string_t dimension = {0};
  pumpkin_plugin_world_method_world_get_name(wborrow, &world_name);
  pumpkin_plugin_world_method_world_get_dimension(wborrow, &dimension);
  snprintf(buf, sizeof(buf), "World: %.*s (%.*s)", (int)world_name.len,
           (const char *)world_name.ptr, (int)dimension.len,
           (const char *)dimension.ptr);
  reply(sender, buf);
  plugin_string_free(&world_name);
  plugin_string_free(&dimension);
  pumpkin_plugin_world_world_drop_own(world);

  snprintf(buf, sizeof(buf),
           "Flying: %s | sneaking: %s | sprinting: %s | on ground: %s",
           pumpkin_plugin_player_method_player_is_flying(borrow) ? "yes" : "no",
           pumpkin_plugin_player_method_player_is_sneaking(borrow) ? "yes"
                                                                   : "no",
           pumpkin_plugin_player_method_player_is_sprinting(borrow) ? "yes"
                                                                    : "no",
           pumpkin_plugin_player_method_player_is_on_ground(borrow) ? "yes"
                                                                   : "no");
  reply(sender, buf);

  snprintf(buf, sizeof(buf), "Skin parts mask: %d",
           (int)pumpkin_plugin_player_method_player_get_skin_parts(borrow));
  reply(sender, buf);

  plugin_string_free(&name);
  plugin_string_free(&locale);
  plugin_string_free(&id_str);
  done.val.ok = 1;

finish_player:
  if (is_player) {
    pumpkin_plugin_player_player_drop_own(player);
  }
finish:
  pumpkin_plugin_command_consumed_args_drop_own(args);
  pumpkin_plugin_command_command_sender_drop_own(sender);
  exports_plugin_handle_command_return(done);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

/* ---- Wiring it up ---- */

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "player-panel-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description =
          "Scenario: inspect and tweak player state with /panel (C).",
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

  pumpkin_plugin_context_permission_t permission = {0};
  plugin_string_dup(&permission.node, "player-panel-c:use");
  plugin_string_dup(&permission.description, "Allows using /panel");
  permission.default_.tag = PUMPKIN_PLUGIN_PERMISSION_PERMISSION_DEFAULT_ALLOW;
  plugin_string_t permission_error = {0};
  if (!pumpkin_plugin_context_method_context_register_permission(
          ctx, &permission, &permission_error)) {
    plugin_string_free(&permission_error);
    pumpkin_plugin_context_context_drop_own(context);
    return finish_load(false, "could not register permission player-panel-c:use");
  }

  plugin_string_t command_name;
  plugin_string_dup(&command_name, "panel");
  plugin_list_string_t names = {.ptr = &command_name, .len = 1};
  plugin_string_t command_description;
  plugin_string_dup(&command_description, "Show player information");
  pumpkin_plugin_context_own_command_t command =
      pumpkin_plugin_command_constructor_command(&names, &command_description);
  plugin_string_free(&command_name);
  plugin_string_free(&command_description);

  pumpkin_plugin_command_method_command_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command(command), CMD_SHOW);

  plugin_string_t fly_name;
  plugin_string_dup(&fly_name, "fly");
  pumpkin_plugin_command_own_command_node_t fly_node =
      pumpkin_plugin_command_static_command_node_literal(&fly_name);
  plugin_string_free(&fly_name);
  pumpkin_plugin_command_method_command_node_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command_node(fly_node), CMD_FLY);
  pumpkin_plugin_command_method_command_then(
      pumpkin_plugin_command_borrow_command(command), fly_node);

  plugin_string_t heal_name;
  plugin_string_dup(&heal_name, "heal");
  pumpkin_plugin_command_own_command_node_t heal_node =
      pumpkin_plugin_command_static_command_node_literal(&heal_name);
  plugin_string_free(&heal_name);
  pumpkin_plugin_command_method_command_node_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command_node(heal_node), CMD_HEAL);
  pumpkin_plugin_command_method_command_then(
      pumpkin_plugin_command_borrow_command(command), heal_node);

  plugin_string_t permission_name;
  plugin_string_dup(&permission_name, "player-panel-c:use");
  plugin_subtask_status_t status =
      pumpkin_plugin_context_method_context_register_command(ctx, command,
                                                             permission_name);
  plugin_string_free(&permission_name);
  pumpkin_plugin_context_context_drop_own(context);

  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    log_info("[player-panel-c] /panel is ready");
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
  log_info("[player-panel-c] /panel is ready");
  return finish_load(true, NULL);
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_load_callback = on_load_callback,
    .handle_command = handle_panel_command,
}))
