/*
 * Scenario 10 - World time and weather (/clock) (C)
 *
 * The same plugin as scenarios/cpp/world_clock.cpp, in C.
 *
 * Commands:
 *   /clock            show the world name, dimension, time and weather
 *   /clock day        set the time to 1000 ticks (morning)
 *   /clock noon       set the time to 6000 ticks
 *   /clock night      set the time to 13000 ticks
 *   /clock clear      stop rain and thunder
 *   /clock rain       start rain, stop thunder
 *   /clock storm      start rain and thunder
 *
 * SetTimeOfDay and the getters are synchronous. SetRaining and SetThundering
 * return a subtask status and may suspend, so the weather subcommands run a
 * two-step state machine in clock_advance(): set rain -> set thunder ->
 * broadcast + finish. handle_command_callback() resumes it when a subtask
 * completes.
 *
 * Build: see examples/Makefile (target build/scenarios/c/world_clock.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
  CMD_SHOW = 1,
  CMD_DAY,
  CMD_NOON,
  CMD_NIGHT,
  CMD_CLEAR,
  CMD_RAIN,
  CMD_STORM,
};

/* State kept while a weather change is waiting on subtasks. */
static pumpkin_plugin_command_own_command_sender_t g_pending_sender;
static pumpkin_plugin_command_own_world_t g_pending_world;
static plugin_waitable_set_t g_wait_set = 0;
static bool g_waiting = false;
static int g_weather_stage = 0; /* 0 = set rain, 1 = set thunder, 2 = done */
static bool g_rain = false;
static bool g_thunder = false;
static char g_who[64];

static void log_info(const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &text);
  plugin_string_free(&text);
}

static pumpkin_plugin_text_own_text_component_t legacy_text(const char *s) {
  plugin_string_t str;
  plugin_string_dup(&str, s);
  pumpkin_plugin_text_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_from_legacy_string(&str);
  plugin_string_free(&str);
  return text;
}

static pumpkin_plugin_text_own_text_component_t plain_text(const char *s) {
  plugin_string_t str;
  plugin_string_dup(&str, s);
  pumpkin_plugin_text_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_text(&str);
  plugin_string_free(&str);
  return text;
}

static void reply(pumpkin_plugin_command_own_command_sender_t sender,
                  const char *message) {
  pumpkin_plugin_command_method_command_sender_send_system_message(
      pumpkin_plugin_command_borrow_command_sender(sender),
      plain_text(message));
}

/* Return from a command handler: free args + sender, send result to host. */
static plugin_callback_code_t end_command(
    pumpkin_plugin_command_own_command_sender_t sender,
    pumpkin_plugin_command_own_consumed_args_t args, int32_t code) {
  pumpkin_plugin_command_consumed_args_drop_own(args);
  pumpkin_plugin_command_command_sender_drop_own(sender);
  plugin_result_s32_command_error_t done = {0};
  done.is_err = false;
  done.val.ok = code;
  exports_plugin_handle_command_return(done);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static const char *weather_name(bool raining, bool thundering) {
  if (thundering) {
    return "thunderstorm";
  }
  return raining ? "raining" : "clear";
}

/* Continue the weather state machine until it waits or finishes. */
static plugin_callback_code_t clock_advance(void) {
  for (;;) {
    if (g_weather_stage == 0) {
      g_weather_stage = 1;
      plugin_subtask_status_t status =
          pumpkin_plugin_world_method_world_set_raining(
              pumpkin_plugin_world_borrow_world(g_pending_world), g_rain);
      if (PLUGIN_SUBTASK_STATE(status) != PLUGIN_SUBTASK_RETURNED) {
        g_wait_set = plugin_waitable_set_new();
        plugin_waitable_join(PLUGIN_SUBTASK_HANDLE(status), g_wait_set);
        g_waiting = true;
        return PLUGIN_CALLBACK_CODE_WAIT(g_wait_set);
      }
      continue;
    }

    if (g_weather_stage == 1) {
      g_weather_stage = 2;
      plugin_subtask_status_t status =
          pumpkin_plugin_world_method_world_set_thundering(
              pumpkin_plugin_world_borrow_world(g_pending_world), g_thunder);
      if (PLUGIN_SUBTASK_STATE(status) != PLUGIN_SUBTASK_RETURNED) {
        g_wait_set = plugin_waitable_set_new();
        plugin_waitable_join(PLUGIN_SUBTASK_HANDLE(status), g_wait_set);
        g_waiting = true;
        return PLUGIN_CALLBACK_CODE_WAIT(g_wait_set);
      }
      continue;
    }

    /* stage 2: both weather calls are done. Broadcast and finish. */
    char message[160];
    snprintf(message, sizeof(message), "[clock] %s changed the weather to %s",
             g_who, weather_name(g_rain, g_thunder));
    pumpkin_plugin_world_method_world_broadcast_system_message(
        pumpkin_plugin_world_borrow_world(g_pending_world),
        legacy_text(message), false);
    reply(g_pending_sender, message);

    pumpkin_plugin_world_world_drop_own(g_pending_world);
    pumpkin_plugin_command_command_sender_drop_own(g_pending_sender);
    plugin_result_s32_command_error_t done = {0};
    done.is_err = false;
    done.val.ok = 1;
    exports_plugin_handle_command_return(done);
    return PLUGIN_CALLBACK_CODE_EXIT;
  }
}

static plugin_callback_code_t handle_clock_command(
    uint32_t command_id,
    pumpkin_plugin_command_own_command_sender_t sender,
    pumpkin_plugin_server_own_server_t server,
    pumpkin_plugin_command_own_consumed_args_t args) {
  pumpkin_plugin_server_server_drop_own(server);

  pumpkin_plugin_command_borrow_command_sender_t borrow =
      pumpkin_plugin_command_borrow_command_sender(sender);
  pumpkin_plugin_command_own_world_t world = {0};
  if (!pumpkin_plugin_command_method_command_sender_world(borrow, &world)) {
    reply(sender, "This command needs a world (run it as a player).");
    return end_command(sender, args, 0);
  }

  if (command_id == CMD_SHOW) {
    pumpkin_plugin_world_borrow_world_t wborrow =
        pumpkin_plugin_world_borrow_world(world);
    plugin_string_t name = {0};
    plugin_string_t dimension = {0};
    pumpkin_plugin_world_method_world_get_name(wborrow, &name);
    pumpkin_plugin_world_method_world_get_dimension(wborrow, &dimension);
    uint64_t time = pumpkin_plugin_world_method_world_get_time_of_day(wborrow);
    bool raining = pumpkin_plugin_world_method_world_is_raining(wborrow);
    bool thundering = pumpkin_plugin_world_method_world_is_thundering(wborrow);

    char buffer[400];
    snprintf(buffer, sizeof(buffer),
             "World %.*s (%.*s): time %llu (day time %llu/24000), weather %s",
             (int)name.len, (const char *)name.ptr, (int)dimension.len,
             (const char *)dimension.ptr, (unsigned long long)time,
             (unsigned long long)(time % 24000),
             weather_name(raining, thundering));
    plugin_string_free(&name);
    plugin_string_free(&dimension);
    reply(sender, buffer);
    pumpkin_plugin_world_world_drop_own(world);
    return end_command(sender, args, 1);
  }

  if (command_id == CMD_DAY || command_id == CMD_NOON || command_id == CMD_NIGHT) {
    uint64_t time = 1000;
    const char *label = "day";
    if (command_id == CMD_NOON) {
      time = 6000;
      label = "noon";
    } else if (command_id == CMD_NIGHT) {
      time = 13000;
      label = "night";
    }
    pumpkin_plugin_world_method_world_set_time_of_day(
        pumpkin_plugin_world_borrow_world(world), time);

    plugin_string_t who = {0};
    pumpkin_plugin_command_method_command_sender_get_name(borrow, &who);
    char message[200];
    snprintf(message, sizeof(message), "[clock] %.*s set the time to %s (%llu)",
             (int)who.len, (const char *)who.ptr, label,
             (unsigned long long)time);
    plugin_string_free(&who);

    pumpkin_plugin_world_method_world_broadcast_system_message(
        pumpkin_plugin_world_borrow_world(world), legacy_text(message), false);
    reply(sender, message);
    pumpkin_plugin_world_world_drop_own(world);
    return end_command(sender, args, 1);
  }

  /* Weather commands: save handles and start the async state machine. */
  plugin_string_t who = {0};
  pumpkin_plugin_command_method_command_sender_get_name(borrow, &who);
  snprintf(g_who, sizeof(g_who), "%.*s", (int)who.len, (const char *)who.ptr);
  plugin_string_free(&who);

  g_rain = command_id == CMD_RAIN || command_id == CMD_STORM;
  g_thunder = command_id == CMD_STORM;
  g_pending_sender = sender;
  g_pending_world = world;
  g_weather_stage = 0;
  pumpkin_plugin_command_consumed_args_drop_own(args);
  return clock_advance();
}

static plugin_callback_code_t handle_command_callback(plugin_event_t *event) {
  if (!g_waiting) {
    return PLUGIN_CALLBACK_CODE_EXIT;
  }
  g_waiting = false;
  plugin_waitable_join(event->waitable, 0);
  plugin_subtask_drop(event->waitable);
  plugin_waitable_set_drop(g_wait_set);
  g_wait_set = 0;
  return clock_advance();
}

/* ---- Wiring it up ---- */

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "world-clock-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description =
          "Scenario: read and change world time and weather (C).",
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

/* Add one literal subcommand to the root command. */
static void add_literal(pumpkin_plugin_command_own_command_t command,
                        const char *name, uint32_t handler_id) {
  plugin_string_t literal;
  plugin_string_dup(&literal, name);
  pumpkin_plugin_command_own_command_node_t node =
      pumpkin_plugin_command_static_command_node_literal(&literal);
  plugin_string_free(&literal);
  pumpkin_plugin_command_method_command_node_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command_node(node), handler_id);
  pumpkin_plugin_command_method_command_then(
      pumpkin_plugin_command_borrow_command(command), node);
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);

  pumpkin_plugin_context_permission_t permission = {0};
  plugin_string_dup(&permission.node, "world-clock-c:use");
  plugin_string_dup(&permission.description, "Allows using /clock");
  permission.default_.tag = PUMPKIN_PLUGIN_PERMISSION_PERMISSION_DEFAULT_ALLOW;
  plugin_string_t permission_error = {0};
  if (!pumpkin_plugin_context_method_context_register_permission(
          ctx, &permission, &permission_error)) {
    plugin_string_free(&permission_error);
    pumpkin_plugin_context_context_drop_own(context);
    return finish_load(false, "could not register permission world-clock-c:use");
  }

  plugin_string_t command_name;
  plugin_string_dup(&command_name, "clock");
  plugin_list_string_t names = {.ptr = &command_name, .len = 1};
  plugin_string_t command_description;
  plugin_string_dup(&command_description,
                    "Inspect or change world time and weather");
  pumpkin_plugin_context_own_command_t command =
      pumpkin_plugin_command_constructor_command(&names, &command_description);
  plugin_string_free(&command_name);
  plugin_string_free(&command_description);

  pumpkin_plugin_command_method_command_execute_with_handler_id(
      pumpkin_plugin_command_borrow_command(command), CMD_SHOW);
  add_literal(command, "day", CMD_DAY);
  add_literal(command, "noon", CMD_NOON);
  add_literal(command, "night", CMD_NIGHT);
  add_literal(command, "clear", CMD_CLEAR);
  add_literal(command, "rain", CMD_RAIN);
  add_literal(command, "storm", CMD_STORM);

  plugin_string_t permission_name;
  plugin_string_dup(&permission_name, "world-clock-c:use");
  plugin_subtask_status_t status =
      pumpkin_plugin_context_method_context_register_command(ctx, command,
                                                             permission_name);
  plugin_string_free(&permission_name);
  pumpkin_plugin_context_context_drop_own(context);

  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    log_info("[world-clock-c] /clock is ready");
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
  log_info("[world-clock-c] /clock is ready");
  return finish_load(true, NULL);
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_load_callback = on_load_callback,
    .handle_command = handle_clock_command,
    .handle_command_callback = handle_command_callback,
}))
