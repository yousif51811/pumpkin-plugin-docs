/* Fragment: read-only inventory query; does not insert/remove items. */
#include "pumpkin_api.h"
static uint32_t count_apples(pumpkin_plugin_player_borrow_player_t player) {
  pumpkin_plugin_player_own_player_inventory_t inventory =
      pumpkin_plugin_player_method_player_get_inventory(player);
  /* PlayerInventory exposes a generic Inventory view through AsInventory. */
  pumpkin_plugin_inventory_own_inventory_t inventory_view =
      pumpkin_plugin_inventory_method_player_inventory_as_inventory(
          pumpkin_plugin_inventory_borrow_player_inventory(inventory));
  plugin_string_t id;
  plugin_string_dup(&id, "minecraft:apple");
  uint32_t count = pumpkin_plugin_inventory_method_inventory_count_item(
      pumpkin_plugin_inventory_borrow_inventory(inventory_view), &id);
  plugin_string_free(&id);
  pumpkin_plugin_inventory_inventory_drop_own(inventory_view);
  pumpkin_plugin_inventory_player_inventory_drop_own(inventory);
  return count;
}
