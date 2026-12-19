/* Fragment: call from a handler with a borrowed server handle. */
#include "pumpkin_api.h"
static bool greet_named_player(pumpkin_plugin_server_borrow_server_t server,
                                const char *name) {
  plugin_string_t query;
  plugin_string_dup(&query, name);
  pumpkin_plugin_server_own_player_t player;
  bool found = pumpkin_plugin_server_method_server_get_player_by_name(
      server, &query, &player);
  plugin_string_free(&query);
  if (!found) return false;

  plugin_string_t message;
  plugin_string_dup(&message, "Hello from my plugin!");
  pumpkin_plugin_text_own_text_component_t text =
      pumpkin_plugin_text_static_text_component_text(&message);
  plugin_string_free(&message);
  pumpkin_plugin_player_method_player_send_system_message(
      pumpkin_plugin_player_borrow_player(player), text, false);
  /* Send consumed text; the lookup's player handle still belongs to us. */
  pumpkin_plugin_player_player_drop_own(player);
  return true;
}
