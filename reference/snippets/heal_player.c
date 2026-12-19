/* Fragment: caller already checked command permissions and player presence. */
#include "pumpkin_api.h"
static void heal_player(pumpkin_plugin_player_borrow_player_t player) {
  float maximum = pumpkin_plugin_player_method_player_get_max_health(player);
  pumpkin_plugin_player_method_player_set_health(player, maximum);
  /* Both calls are synchronous; player is borrowed, so do not drop it here. */
}
