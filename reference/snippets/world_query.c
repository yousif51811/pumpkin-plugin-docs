/* Fragment: query the player's current world and read its time. */
#include "pumpkin_api.h"
static uint64_t player_world_time(pumpkin_plugin_player_borrow_player_t player) {
  pumpkin_plugin_player_own_world_t world =
      pumpkin_plugin_player_method_player_get_world(player);
  uint64_t time = pumpkin_plugin_world_method_world_get_time_of_day(
      pumpkin_plugin_world_borrow_world(world));
  pumpkin_plugin_world_world_drop_own(world);
  return time;
}
