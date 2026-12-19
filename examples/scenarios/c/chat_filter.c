/*
 * Scenario 9 - Filter and rewrite chat messages (C)
 *
 * The same plugin as scenarios/cpp/chat_filter.cpp, in C.
 *
 * Blocking PlayerChat handler:
 *   - messages containing "badword", "buy gold" or "scam link" are cancelled
 *     (case-insensitive)
 *   - allowed messages get a "[chat] " prefix
 *   - allowed messages containing "caps" are rewritten in upper case
 *
 * When you edit the event, call set_player_chat(event, &chat). That consumes
 * the handles inside "chat", so do NOT also call ..._chat_event_free().
 * When you leave the event alone, free the copy instead.
 *
 * Build: see examples/Makefile (target build/scenarios/c/chat_filter.wasm)
 */
#include "pumpkin_api.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void lower_copy(const char *in, char *out, size_t cap) {
  size_t i = 0;
  for (; in[i] != '\0' && i + 1 < cap; ++i) {
    char c = in[i];
    out[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
  }
  out[i] = '\0';
}

static void send_plain(pumpkin_plugin_player_own_player_t player, const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_text_own_text_component_t component =
      pumpkin_plugin_text_static_text_component_text(&text);
  plugin_string_free(&text);
  pumpkin_plugin_player_method_player_send_system_message(
      pumpkin_plugin_player_borrow_player(player), component, false);
}

static plugin_callback_code_t on_player_chat(
    uint32_t event_id, plugin_own_server_instance_t server,
    plugin_borrow_event_t event) {
  (void)event_id;

  pumpkin_plugin_event_player_chat_event_t chat = {0};
  if (pumpkin_plugin_event_method_event_get_player_chat(event, &chat)) {
    char message[512];
    char lower[512];
    snprintf(message, sizeof(message), "%.*s", (int)chat.message.len,
             (const char *)chat.message.ptr);
    lower_copy(message, lower, sizeof(lower));

    bool blocked = strstr(lower, "badword") != NULL ||
                   strstr(lower, "buy gold") != NULL ||
                   strstr(lower, "scam link") != NULL;

    if (blocked) {
      send_plain(chat.player,
                 "Your message was blocked by the chat filter.");
      chat.cancelled = true;
      /* Hand the edited event back; this consumes the handles in chat. */
      pumpkin_plugin_event_method_event_set_player_chat(event, &chat);
    } else {
      /* Build the new message text. */
      char rewritten[560];
      if (strstr(lower, "caps") != NULL) {
        for (size_t i = 0; message[i] != '\0'; ++i) {
          if (message[i] >= 'a' && message[i] <= 'z') {
            message[i] = (char)(message[i] - 'a' + 'A');
          }
        }
      }
      snprintf(rewritten, sizeof(rewritten), "[chat] %s", message);

      /* Replace the owned message string in our copy of the event. */
      plugin_string_free(&chat.message);
      plugin_string_dup(&chat.message, rewritten);

      /* Hand the edited event back; consumes all owned handles in chat. */
      pumpkin_plugin_event_method_event_set_player_chat(event, &chat);
    }
  }

  pumpkin_plugin_server_server_drop_own(server);
  exports_plugin_handle_event_return();
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  pumpkin_metadata_t metadata = {
      .name = "chat-filter-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Scenario: blocks and rewrites chat messages (C).",
  };
  return metadata;
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_borrow_context_t ctx =
      pumpkin_plugin_context_borrow_context(context);
  /* blocking = true is required for changes to the event to stick. */
  pumpkin_plugin_context_method_context_register_event(
      ctx, (uint32_t)(uintptr_t)&on_player_chat,
      PUMPKIN_PLUGIN_EVENT_EVENT_TYPE_PLAYER_CHAT,
      PUMPKIN_PLUGIN_EVENT_EVENT_PRIORITY_NORMAL, true);
  pumpkin_plugin_context_context_drop_own(context);

  pumpkin_plugin_enchantments_result_void_string_t ok = {0};
  ok.is_err = false;
  exports_plugin_on_load_return(ok);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .handle_event = on_player_chat,
}))
