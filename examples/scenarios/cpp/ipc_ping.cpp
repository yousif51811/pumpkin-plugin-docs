/*
 * Scenario 5 - Two plugins talking over IPC (C++)
 *
 * IPC = "inter-plugin communication": one plugin sends bytes to another
 * plugin and waits for a reply. This example plays both sides:
 *
 *   - ANY plugin that sends bytes to "ipc-echo-cpp" gets them back wrapped
 *     as "pong from <sender>: <text>" (see handle_ipc below).
 *   - The "/ipc <plugin> <message>" command sends bytes to another loaded
 *     plugin and prints its answer in chat.
 *
 * Try it:
 *   1. Build this plugin and copy it twice into plugins/.
 *   2. Keep one copy as "ipc-echo-cpp". In the other copy, change the metadata
 *      name to "ipc-sender-cpp" AND change the permission node "ipc-echo-cpp:use"
 *      to "ipc-sender-cpp:use" (the server requires a permission node to start
 *      with the plugin's own metadata name).
 *   3. In game run:  /ipc ipc-echo-cpp hello there
 *      Chat shows:   Reply from ipc-echo-cpp: pong from ipc-sender-cpp: hello there
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/ipc_ping.wasm)
 */
#include "pumpkin_api.hpp"
#include <span>
#include <string>
#include <string_view>

namespace api = pumpkin::plugin;

/* Copy a std::string into the wit::vector<uint8_t> the API uses for bytes. */
static wit::vector<uint8_t> bytes_of(std::string_view text) {
  auto bytes = wit::vector<uint8_t>::allocate(text.size());
  for (size_t i = 0; i < text.size(); ++i) {
    bytes[i] = static_cast<uint8_t>(text[i]);
  }
  return bytes;
}

/* ---- 1. Answering other plugins ---- */

/* Runs when ANOTHER plugin sends us a message. Return the reply bytes. */
static wit::Task<std::expected<wit::vector<uint8_t>, wit::string>>
handle_ipc(std::string_view sender, std::span<const uint8_t> message) {
  std::string text(reinterpret_cast<const char *>(message.data()), message.size());
  std::string reply = "pong from " + std::string(sender) + ": " + text;
  co_return bytes_of(reply);
}

/* ---- 2. Sending a message to another plugin ---- */

/* Read a text argument from the command. */
static std::string arg_string(api::command::ConsumedArgs &args,
                              std::string_view key) {
  api::command::Arg value = args.GetValue(key);
  if (const auto *simple =
          std::get_if<api::command::Arg::Simple>(&value.variants)) {
    return simple->value.to_string();
  }
  if (const auto *msg = std::get_if<api::command::Arg::Msg>(&value.variants)) {
    return msg->value.to_string();
  }
  return {};
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
ipc_command(api::command::CommandSender sender, api::server::Server,
            api::command::ConsumedArgs args) {
  const std::string target = arg_string(args, "plugin");
  const std::string text = arg_string(args, "message");

  /*
   * SendIpcMessage gives us a doubly nested result:
   *   outer error     = we could not reach that plugin (not loaded, or ourselves)
   *   inner error     = the plugin ran but replied with an error string
   *   inner success   = the reply bytes
   * The call suspends while the other plugin works, hence co_await.
   */
  auto sent = co_await api::ipc::SendIpcMessage(wit::string::from_view(target),
                                                bytes_of(text));

  std::string answer;
  if (!sent) {
    answer = "No plugin named \"" + target + "\" is loaded (or it is this plugin).";
  } else if (!sent->has_value()) {
    answer = "The plugin answered with an error: " + sent->error().to_string();
  } else {
    const auto &bytes = sent->value();
    answer = "Reply from " + target + ": " +
             std::string(reinterpret_cast<const char *>(bytes.data()),
                         bytes.size());
  }

  sender.SendSystemMessage(api::text::TextComponent::Text(answer));
  co_return 1;
}

/* ---- 3. Wiring it up ---- */

pumpkin::Metadata get_metadata() {
  return {
      .name = "ipc-echo-cpp",
      .version = "0.1.0",
      .description = "Scenario: send IPC messages and answer them (C++).",
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  /* Permission for the command, granted to everyone by default. */
  const bool ok = context
                      .RegisterPermission({
                          .node = wit::string::from_view("ipc-echo-cpp:use"),
                          .description = wit::string::from_view("Allows using /ipc"),
                          .default_ = {api::permission::PermissionDefault::Allow{}},
                          .children = {},
                      })
                      .has_value();
  if (!ok) {
    api::logging::Log(api::logging::Level::kError,
                      "[ipc-echo-cpp] could not register permission ipc:use");
    co_return {};
  }

  /* /ipc <plugin> <message...> */
  static constexpr std::string_view names[] = {"ipc"};
  api::command::Command command(names, "Send an IPC message to another plugin");

  auto plugin_node = api::command::CommandNode::Argument(
      "plugin", api::command::ArgumentType{api::command::ArgumentType::String{
                    api::command::StringType::kSingleWord}});
  auto message_node = api::command::CommandNode::Argument(
      "message", api::command::ArgumentType{api::command::ArgumentType::String{
                     api::command::StringType::kGreedy}});
  pumpkin::execute_with_handler(message_node, ipc_command);
  plugin_node.Then(std::move(message_node));
  command.Then(std::move(plugin_node));

  co_await context.RegisterCommand(std::move(command),
                                   wit::string::from_view("ipc-echo-cpp:use"));
  api::logging::Log(api::logging::Level::kInfo, "[ipc-echo-cpp] /ipc is ready");
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
    .handle_ipc_message = handle_ipc,
})
