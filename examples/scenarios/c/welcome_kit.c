/*
 * Scenario 8 - Welcome kit on join (C)
 *
 * The same plugin as scenarios/cpp/welcome_kit.cpp, in C.
 *
 * A non-blocking PlayerJoin handler that mixes sync calls (title, sound,
 * particles) with async calls (give item, teleport). Because C has no
 * co_await, advance_welcome() runs a small stage machine:
 *
 *   stage 0  start GiveItem(diamond sword)   -> wait or continue
 *   stage 1  start GiveItem(golden apples)   -> wait or continue
 *   stage 2  start Teleport(world spawn)     -> wait or continue
 *   stage 3  clean up handles, finish event
 *
 * When an async call returns PLUGIN_SUBTASK_RETURNED it already finished, so
 * advance_welcome() moves straight to the next stage. Otherwise it returns
 * PLUGIN_CALLBACK_CODE_WAIT(set) and the server calls on_event_callback()
 * when the subtask completes; that resumes advance_welcome().
 *
 * Build: see examples/Makefile (target build/scenarios/c/welcome_kit.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Handles kept alive while the async chain runs. */
static pumpkin_plugin_player_own_player_t g_player;
static pumpkin_plugin_inventory_own_player_inventory_t g_inventory;
static pumpkin_plugin_inventory_option_own_item_stack_t g_leftover;
static plugin_waitable_set_t g_wait_set = 0;
static bool g_waiting = false;
static int g_stage = 0;

/* Build a text component from a legacy string like "§6Hello". */
static pumpkin_plugin_player_own_text_component_t legacy_text(const char *s) {
  plugin_string_t str;
  plugin_string_dup(&str, s);
  pumpkin_plugin_player_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_from_legacy_string(&str);
  plugin_string_free(&str);
  return text;
}

static pumpkin_plugin_player_own_text_component_t plain_text(const char *s) {
  plugin_string_t str;
  plugin_string_dup(&str, s);
  pumpkin_plugin_player_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_text(&str);
  plugin_string_free(&str);
  return text;
}

static void free_leftover(void) {
  pumpkin_plugin_inventory_option_own_item_stack_free(&g_leftover);
  memset(&g_leftover, 0, sizeof(g_leftover));
}

/* Start one GiveItem call; on return g_leftover holds any leftover stack. */
static plugin_subtask_status_t start_give(const char *item_id, uint8_t count) {
  plugin_string_t key;
  plugin_string_dup(&key, item_id);
  pumpkin_plugin_inventory_own_item_stack_t stack =
      pumpkin_plugin_item_stack_constructor_item_stack(&key, count);
  plugin_string_free(&key);

  memset(&g_leftover, 0, sizeof(g_leftover));
  return pumpkin_plugin_inventory_method_player_inventory_give_item(
      pumpkin_plugin_inventory_borrow_player_inventory(g_inventory), stack,
      true, &g_leftover);
}

/* Start the teleport to the shared world spawn. */
static plugin_subtask_status_t start_teleport(void) {
  pumpkin_plugin_player_borrow_player_t borrow =
      pumpkin_plugin_player_borrow_player(g_player);

  pumpkin_plugin_player_own_world_t world =
      pumpkin_plugin_player_method_player_get_world(borrow);
  pumpkin_plugin_world_world_spawn_location_t spawn = {0};
  pumpkin_plugin_world_method_world_get_spawn_location(
      pumpkin_plugin_world_borrow_world(world), &spawn);

  pumpkin_plugin_player_method_player_teleport_args_t args = {0};
  args.self = borrow;
  args.position.f0 = (double)spawn.pos.x + 0.5;
  args.position.f1 = (double)spawn.pos.y + 1.0;
  args.position.f2 = (double)spawn.pos.z + 0.5;
  args.yaw.is_some = true;
  args.yaw.val = spawn.yaw;
  args.pitch.is_some = true;
  args.pitch.val = spawn.pitch;
  args.world = world;
  return pumpkin_plugin_player_method_player_teleport(&args);
}

/* Turn a subtask status into either WAIT or the -1 "continue now" sentinel. */
static plugin_callback_code_t wait_or_continue(plugin_subtask_status_t status) {
  if (PLUGIN_SUBTASK_STATE(status) == PLUGIN_SUBTASK_RETURNED) {
    return (plugin_callback_code_t)-1;
  }
  g_wait_set = plugin_waitable_set_new();
  plugin_waitable_join(PLUGIN_SUBTASK_HANDLE(status), g_wait_set);
  g_waiting = true;
  return PLUGIN_CALLBACK_CODE_WAIT(g_wait_set);
}

static void finish_join(void) {
  free_leftover();
  pumpkin_plugin_inventory_player_inventory_drop_own(g_inventory);
  pumpkin_plugin_player_player_drop_own(g_player);
  exports_plugin_handle_event_return();
}

static plugin_callback_code_t advance_welcome(void) {
  for (;;) {
    if (g_stage == 0) {
      g_stage = 1;
      plugin_callback_code_t w = wait_or_continue(
          start_give("minecraft:diamond_sword", 1));
      if (w != (plugin_callback_code_t)-1) {
        return w;
      }
    } else if (g_stage == 1) {
      free_leftover();
      g_stage = 2;
      plugin_callback_code_t w =
          wait_or_continue(start_give("minecraft:golden_apple", 8));
      if (w != (plugin_callback_code_t)-1) {
        return w;
      }
    } else if (g_stage == 2) {
      free_leftover();
      g_stage = 3;
      plugin_callback_code_t w = wait_or_continue(start_teleport());
      if (w != (plugin_callback_code_t)-1) {
        return w;
      }
    } else {
      /* Action bar reminder, then drop all owned handles. */
      pumpkin_plugin_player_method_player_show_actionbar(
          pumpkin_plugin_player_borrow_player(g_player),
          plain_text("Welcome! Type /skin, /panel or /clock if the plugin is "
                     "installed."));
      finish_join();
      return PLUGIN_CALLBACK_CODE_EXIT;
    }
  }
}

static plugin_callback_code_t on_player_join(
    uint32_t event_id, plugin_own_server_instance_t server,
    plugin_borrow_event_t event) {
  (void)event_id;
  pumpkin_plugin_server_server_drop_own(server);

  pumpkin_plugin_event_player_join_event_t join = {0};
  if (!pumpkin_plugin_event_method_event_get_player_join(event, &join)) {
    exports_plugin_handle_event_return();
    return PLUGIN_CALLBACK_CODE_EXIT;
  }
  /* We only use the player handle; the join message is not edited. */
  pumpkin_plugin_text_text_component_drop_own(join.join_message);
  g_player = join.player;

  pumpkin_plugin_player_borrow_player_t borrow =
      pumpkin_plugin_player_borrow_player(g_player);

  plugin_string_t name = {0};
  pumpkin_plugin_player_method_player_get_name(borrow, &name);

  char title[160];
  snprintf(title, sizeof(title), "§6Welcome, %.*s!", (int)name.len,
           (const char *)name.ptr);
  pumpkin_plugin_player_method_player_send_title_animation(borrow, 5, 70, 15);
  pumpkin_plugin_player_method_player_show_title(borrow, legacy_text(title));
  pumpkin_plugin_player_method_player_show_subtitle(
      borrow,
      plain_text("Starter kit: diamond sword + golden apples"));
  plugin_string_free(&name);

  pumpkin_plugin_player_method_player_play_sound(
      borrow, PUMPKIN_PLUGIN_SOUNDS_SOUND_ENTITY_PLAYER_LEVELUP,
      PUMPKIN_PLUGIN_SOUNDS_SOUND_CATEGORY_PLAYERS, 1.0f, 1.0f);

  pumpkin_plugin_player_position_t pos = {0, 0, 0};
  pumpkin_plugin_player_method_player_get_position(borrow, &pos);
  pumpkin_plugin_player_position_t particle_pos = {pos.f0, pos.f1 + 1.0,
                                                   pos.f2};
  pumpkin_plugin_player_position_t offset = {0.5, 0.5, 0.5};
  pumpkin_plugin_player_method_player_spawn_particles(
      borrow, PUMPKIN_PLUGIN_PARTICLES_PARTICLE_HAPPY_VILLAGER, &particle_pos,
      24, &offset, 0.05f);

  g_inventory = pumpkin_plugin_player_method_player_get_inventory(borrow);
  g_stage = 0;
  return advance_welcome();
}

/* Resumes the async chain after GiveItem / Teleport completes. */
static plugin_callback_code_t on_event_callback(plugin_event_t *event) {
  if (!g_waiting) {
    return PLUGIN_CALLBACK_CODE_EXIT;
  }
  g_waiting = false;
  plugin_waitable_join(event->waitable, 0);
  plugin_subtask_drop(event->waitable);
  plugin_waitable_set_drop(g_wait_set);
  g_wait_set = 0;
  return advance_welcome();
}

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "welcome-kit-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description =
          "Scenario: titles, sounds, items and teleport on join (C).",
  };
  return metadata;
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);
  pumpkin_plugin_context_method_context_register_event(
      ctx, (uint32_t)(uintptr_t)&on_player_join,
      PUMPKIN_PLUGIN_EVENT_EVENT_TYPE_PLAYER_JOIN,
      PUMPKIN_PLUGIN_EVENT_EVENT_PRIORITY_NORMAL, false);
  pumpkin_plugin_context_context_drop_own(context);

  pumpkin_plugin_enchantments_result_void_string_t ok = {0};
  ok.is_err = false;
  exports_plugin_on_load_return(ok);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .handle_event = on_player_join,
    .handle_event_callback = on_event_callback,
}))
