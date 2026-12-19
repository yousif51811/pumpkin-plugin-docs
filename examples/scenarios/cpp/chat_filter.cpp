/*
 * Scenario 9 - Filter and rewrite chat messages (C++)
 *
 * A blocking PlayerChat handler that:
 *   - cancels messages containing any blocked phrase
 *     ("badword", "buy gold", "scam link")
 *   - tells the sender why their message was blocked
 *   - prefixes every allowed message with "[chat] "
 *
 * blocking = true is required: only blocking handlers may edit the event and
 * have the server use the edited copy. The check is case-insensitive.
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/chat_filter.wasm)
 */
#include "pumpkin_api.hpp"
#include <string>
#include <string_view>

namespace api = pumpkin::plugin;

static std::string lower_copy(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    out.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a')
                                         : c);
  }
  return out;
}

static bool contains_word(std::string_view lower_message,
                          std::string_view lower_word) {
  return lower_message.find(lower_word) != std::string_view::npos;
}

static wit::Task<void> on_player_chat(api::server::Server,
                                      const api::event::Event &event) {
  /* SHARP EDGE (wit-bindgen 0.64.1): re-wrap the borrowed event. */
  const api::event::Event borrowed{wit::ResourceImportBase{
      static_cast<int32_t>(reinterpret_cast<uintptr_t>(&event))}};
  auto chat = borrowed.GetPlayerChat();
  if (!chat || chat->cancelled) {
    co_return;
  }

  const std::string message = chat->message.to_string();
  const std::string lower = lower_copy(message);

  /* 1. Blocked phrases: cancel the event and explain to the sender. */
  if (contains_word(lower, "badword") || contains_word(lower, "buy gold") ||
      contains_word(lower, "scam link")) {
    chat->cancelled = true;
    chat->player.SendSystemMessage(api::text::TextComponent::FromLegacyString(
        "§cYour message was blocked by the chat filter."),
        false);
    (void)borrowed.SetPlayerChat(std::move(*chat));
    co_return;
  }

  /* 2. Allowed message that mentions "caps": rewrite it in upper case and
        add our prefix, showing how to replace the message text. */
  if (lower.find("caps") != std::string::npos) {
    std::string upper = message;
    for (char &c : upper) {
      if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
      }
    }
    chat->message = wit::string::from_view("[chat] " + upper);
    (void)borrowed.SetPlayerChat(std::move(*chat));
    co_return;
  }

  /* 3. Every other message just gets a prefix. */
  chat->message = wit::string::from_view("[chat] " + message);
  (void)borrowed.SetPlayerChat(std::move(*chat));
  co_return;
}

pumpkin::Metadata get_metadata() {
  return {
      .name = "chat-filter-cpp",
      .version = "0.1.0",
      .description = "Scenario: blocks and rewrites chat messages (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  /* blocking = true is required for changes to the event to stick. */
  pumpkin::register_event(context, on_player_chat,
                          api::event::EventType::kPlayerChat,
                          api::event::EventPriority::kNormal, true);
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
