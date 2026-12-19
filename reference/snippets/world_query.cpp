/* Fragment: query the player's current world and read its time. */
#include "pumpkin_api.hpp"
namespace api = pumpkin::plugin;
static uint64_t player_world_time(const api::player::Player &player) {
  auto world = player.GetWorld();
  return world.GetTimeOfDay();
}
