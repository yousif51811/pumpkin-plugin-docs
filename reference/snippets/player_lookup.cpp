/* Fragment: call from a handler; server is borrowed for this function. */
#include "pumpkin_api.hpp"
namespace api = pumpkin::plugin;
static bool greet_named_player(const api::server::Server &server,
                               std::string_view name) {
  auto player = server.GetPlayerByName(name);
  if (!player) return false;
  player->SendSystemMessage(
      api::text::TextComponent::Text("Hello from my plugin!"), false);
  return true; // the optional owns the player handle; RAII cleans it up
}
