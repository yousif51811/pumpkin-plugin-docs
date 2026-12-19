/* Fragment: caller already checked command permissions and player presence. */
#include "pumpkin_api.hpp"
namespace api = pumpkin::plugin;
static void heal_player(const api::player::Player &player) {
  player.SetHealth(player.GetMaxHealth()); // synchronous, no co_await
}
