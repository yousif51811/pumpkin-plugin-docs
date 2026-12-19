/* Fragment: read-only inventory query; does not insert/remove items. */
#include "pumpkin_api.hpp"
namespace api = pumpkin::plugin;
static uint32_t count_apples(const api::player::Player &player) {
  auto inventory = player.GetInventory();
  auto inventory_view = inventory.AsInventory();
  return inventory_view.CountItem("minecraft:apple");
}
