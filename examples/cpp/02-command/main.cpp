/*
 * 02 - Slash command (C++)
 *
 * Adds a "/hello <name>" command that replies to whoever ran it.
 * Shows:
 *   - registering a permission node (who is allowed to run the command)
 *   - building a command with one required argument
 *   - answering the command sender
 *
 * Build with wasi-sdk 34:
 *   wasm32-wasip3-clang++ -Oz -std=c++23 -fbracket-depth=1024 -fno-exceptions \
 *       -I$PUMPKIN_API_DIR/include \
 *       $PUMPKIN_API_DIR/lib/libpumpkin-api-cpp.a main.cpp \
 *       -o command-cpp.wasm -mexec-model=reactor
 */
#include "pumpkin_api.hpp"
#include <string>

namespace api = pumpkin::plugin;

/* Runs when a player (or the console) types "/hello <name>". */
static wit::Task<std::expected<int32_t, api::command::CommandError>>
hello_handler(api::command::CommandSender sender, api::server::Server,
              api::command::ConsumedArgs args) {
  /* "args" holds what the player typed after the command name. */
  api::command::Arg arg = args.GetValue("name");
  std::string name = "world";
  if (const auto *text = std::get_if<api::command::Arg::Simple>(&arg.variants)) {
    name = std::string(text->value.get_view());
  }

  std::string reply = "Hello, " + name + "!";
  sender.SendSystemMessage(api::text::TextComponent::Text(reply));

  /* The number is the command's "result count"; 1 means success. */
  co_return 1;
}

/* Called from on_load. Registers the permission, then the command. */
static wit::Task<void> register_hello_command(const api::context::Context &context) {
  /* 1. A permission node. "Allow" means every player has it by default. */
  const bool ok = context
                      .RegisterPermission({
                          .node = wit::string::from_view("hello-cpp:use"),
                          .description = wit::string::from_view("Allows using /hello"),
                          .default_ = {api::permission::PermissionDefault::Allow{}},
                          .children = {},
                      })
                      .has_value();
  if (!ok) {
    api::logging::Log(api::logging::Level::kError,
                      "[hello-cpp] could not register permission hello:use");
    co_return;
  }

  /* 2. The command: names, description, then a tree of nodes. */
  static constexpr std::string_view names[] = {"hello"};
  api::command::Command command(names, "Greet someone");

  /* A required <name> argument that may contain spaces (quoted in chat). */
  auto name_node = api::command::CommandNode::Argument(
      "name", api::command::ArgumentType{
                  api::command::ArgumentType::String{
                      api::command::StringType::kQuotable}});
  pumpkin::execute_with_handler(name_node, hello_handler);
  command.Then(std::move(name_node));

  /* 3. Hand it to the server. This can suspend, hence "co_await". */
  co_await context.RegisterCommand(std::move(command),
                                   wit::string::from_view("hello-cpp:use"));
}

pumpkin::Metadata get_metadata() {
  return {
      .name = "hello-cpp",
      .version = "0.1.0",
      .description = "Example: a /hello <name> command in C++.",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  co_await register_hello_command(context);
  api::logging::Log(api::logging::Level::kInfo, "[hello-cpp] /hello is ready");
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
