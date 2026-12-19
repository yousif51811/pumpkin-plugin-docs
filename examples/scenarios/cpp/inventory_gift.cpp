/* Complete test plugin: /giftapple gives one apple. The permission defaults
 * to Allow for demonstration; restrict it before deployment. */
#include "pumpkin_api.hpp"
#include <string_view>
namespace api = pumpkin::plugin;
static wit::Task<std::expected<int32_t, api::command::CommandError>>
gift_command(api::command::CommandSender sender, api::server::Server,
             api::command::ConsumedArgs) {
  auto player = sender.AsPlayer();
  if (!player) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Only players can receive an apple."));
    co_return 0;
  }
  auto inventory = player->GetInventory();
  auto stack = api::item_stack::ItemStack("minecraft:apple", 1);
  /* true deliberately drops overflow, rather than losing it silently. */
  auto leftover = co_await inventory.GiveItem(std::move(stack), true);
  (void)leftover; // the contract returns none when drop_leftover is true
  sender.SendSystemMessage(api::text::TextComponent::Text(
      "Gave one apple; overflow drops at your feet."));
  co_return 1;
}
pumpkin::Metadata get_metadata() {
  return {.name = "inventory-gift-cpp", .version = "0.1.0",
          .description = "Example: give one apple with explicit overflow policy"};
}
wit::Task<std::expected<void, wit::string>> on_load(api::context::Context ctx) {
  auto permission = ctx.RegisterPermission({
      .node = wit::string::from_view("inventory-gift-cpp:use"),
      .description = wit::string::from_view("Receive a test apple"),
      .default_ = {api::permission::PermissionDefault::Allow{}}, .children = {}});
  if (!permission) co_return std::unexpected(std::move(permission.error()));
  static constexpr std::string_view names[] = {"giftapple"};
  api::command::Command command(names, "Give the caller one apple");
  pumpkin::execute_with_handler(command, gift_command);
  co_await ctx.RegisterCommand(std::move(command),
                              wit::string::from_view("inventory-gift-cpp:use"));
  co_return std::expected<void, wit::string>{};
}
REGISTER_PUMPKIN_PLUGIN({.get_metadata = get_metadata, .on_load = on_load})
