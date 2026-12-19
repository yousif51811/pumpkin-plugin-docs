/*
 * Scenario 7 - Fetch and apply a player's Mojang skin (C++)
 *
 * When a player logs in this plugin:
 *   1. Looks in its data folder for a cached copy of the player's skin
 *      (plugins/data/skin-http-cpp/<name>.skin).
 *   2. On a cache miss, asks Mojang who the player is and what their skin is:
 *        GET api.mojang.com/users/profiles/minecraft/<name>
 *        GET sessionserver.mojang.com/session/minecraft/profile/<id>?unsigned=false
 *   3. Applies the texture ("value" + optional "signature") with
 *      Player::SetSkin() and sets the visible skin parts with
 *      Player::SetSkinParts().
 *   4. Saves the result to the cache file so later logins need no network.
 *
 * The PlayerLogin handler is registered as a BLOCKING handler. Pumpkin awaits
 * blocking handlers before finishing login, so the skin is set before the
 * player is admitted and the HTTP call can safely be co_awaited here.
 *
 * Commands:
 *   /skin             show the current texture/signature state and part mask
 *   /skin reload      ignore the cache, fetch from Mojang and re-apply
 *   /skin parts <n>   set the visible skin part bitmask (0-127)
 *
 * Requirements:
 *   - metadata permissions "fs.read.data", "fs.write.data", "http.outbound"
 *   - examples/common/http_cpp.hpp + vendor/wasihttp/cpp/ (linked by
 *     scripts/verify.sh and examples/Makefile)
 *
 * Rename the plugin? Change the metadata name AND the permission node
 * "skin-http-cpp:use" to "<your-name>:use" (permission nodes must start with
 * the plugin's metadata name).
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/skin_http.wasm)
 */
#include "pumpkin_api.hpp"
#include "../../common/http_cpp.hpp"

#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace api = pumpkin::plugin;

struct SkinData {
  std::string value;     // base64 texture blob
  std::string signature; // may be empty
  int parts = 127;       // skin part bitmask 0..127
};

static std::string g_data_folder;

static void log_info(const std::string &message) {
  api::logging::Log(api::logging::Level::kInfo, std::string_view{message});
}

/* Usernames only contain [A-Za-z0-9_], but sanitize anyway before using the
   name inside a file path. */
static std::string safe_name(std::string_view name) {
  std::string out;
  for (char c : name) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '_' || c == '-') {
      out.push_back(c);
    } else {
      out.push_back('_');
    }
  }
  return out.empty() ? std::string{"player"} : out;
}

static std::string cache_path(std::string_view name) {
  return g_data_folder + "/" + safe_name(name) + ".skin";
}

/* Cache file format: three lines -> value, signature (may be blank), parts. */
static bool load_cache(std::string_view name, SkinData &out) {
  FILE *file = std::fopen(cache_path(name).c_str(), "r");
  if (!file) {
    return false;
  }
  char line[4096];
  std::string value;
  std::string signature;
  int parts = 127;

  if (std::fgets(line, sizeof(line), file)) {
    value = line;
  }
  if (value.empty() || !std::fgets(line, sizeof(line), file)) {
    std::fclose(file);
    return false;
  }
  signature = line;
  (void)std::fscanf(file, "%d", &parts);
  std::fclose(file);

  auto strip_newline = [](std::string &text) {
    while (!text.empty() &&
           (text.back() == '\n' || text.back() == '\r')) {
      text.pop_back();
    }
  };
  strip_newline(value);
  strip_newline(signature);
  if (value.empty()) {
    return false;
  }
  if (parts < 0 || parts > 127) {
    parts = 127;
  }
  out.value = std::move(value);
  out.signature = std::move(signature);
  out.parts = parts;
  return true;
}

static void save_cache(std::string_view name, const SkinData &skin) {
  FILE *file = std::fopen(cache_path(name).c_str(), "w");
  if (!file) {
    log_info("[skin-http-cpp] could not write cache for " +
             std::string(name));
    return;
  }
  std::fprintf(file, "%s\n%s\n%d\n", skin.value.c_str(),
               skin.signature.c_str(), skin.parts);
  std::fclose(file);
}

/* Push the skin and part mask to the player. */
static void apply_skin(const api::player::Player &player,
                       const SkinData &skin) {
  api::player::PlayerSkin textures{
      .value = wit::string::from_view(skin.value),
      .signature = skin.signature.empty()
                       ? std::nullopt
                       : std::optional<wit::string>{
                             wit::string::from_view(skin.signature)},
  };
  player.SetSkin(std::move(textures));
  player.SetSkinParts(static_cast<api::player::SkinParts>(skin.parts & 0x7f));
}

/* Ask Mojang for the player's current texture. Returns false on 404, network
   error, or any unexpected response. */
static wit::Task<bool> fetch_mojang_skin(std::string_view name,
                                         SkinData &out) {
  auto profile = co_await http::Get(
      "api.mojang.com", "/users/profiles/minecraft/" + std::string(name));
  if (!profile.ok || profile.status != 200) {
    log_info("[skin-http-cpp] Mojang profile lookup failed for " +
             std::string(name) + " (ok=" + (profile.ok ? "1" : "0") +
             " status=" + std::to_string(profile.status) + ")");
    co_return false;
  }
  auto id = http::json_string(profile.body, "id");
  if (!id || id->empty()) {
    log_info("[skin-http-cpp] profile JSON had no id");
    co_return false;
  }

  auto session = co_await http::Get(
      "sessionserver.mojang.com",
      "/session/minecraft/profile/" + *id + "?unsigned=false");
  if (!session.ok || session.status != 200) {
    log_info("[skin-http-cpp] session profile failed (status=" +
             std::to_string(session.status) + ")");
    co_return false;
  }
  auto value = http::json_string(session.body, "value");
  if (!value || value->empty()) {
    log_info("[skin-http-cpp] session JSON had no texture value");
    co_return false;
  }
  auto signature = http::json_string(session.body, "signature");
  out.value = std::move(*value);
  out.signature = signature ? std::move(*signature) : std::string{};
  co_return true;
}

/* ---- 1. Blocking login handler ---- */

static wit::Task<void> on_player_login(api::server::Server,
                                       const api::event::Event &event) {
  /* SHARP EDGE (wit-bindgen 0.64.1): re-wrap the borrowed event. */
  const api::event::Event borrowed{wit::ResourceImportBase{
      static_cast<int32_t>(reinterpret_cast<uintptr_t>(&event))}};
  auto login = borrowed.GetPlayerLogin();
  if (!login) {
    co_return;
  }

  const std::string name = login->player.GetName().to_string();
  SkinData skin;
  if (load_cache(name, skin)) {
    apply_skin(login->player, skin);
    log_info("[skin-http-cpp] applied cached skin for " + name +
             " (parts=" + std::to_string(skin.parts) + ")");
    co_return;
  }

  if (co_await fetch_mojang_skin(name, skin)) {
    /* Keep whatever part mask the player's client already reported. */
    skin.parts = static_cast<int>(login->player.GetSkinParts()) & 0x7f;
    save_cache(name, skin);
    apply_skin(login->player, skin);
    log_info("[skin-http-cpp] fetched and applied skin for " + name +
             " (value=" + std::to_string(skin.value.size()) +
             " bytes, signature=" + (skin.signature.empty() ? "no" : "yes") +
             ", parts=" + std::to_string(skin.parts) + ")");
  } else {
    log_info("[skin-http-cpp] no Mojang skin for " + name +
             "; allowing login with the default skin");
  }
  co_return;
}

/* ---- 2. /skin commands ---- */

static std::string describe_skin(const api::player::Player &player) {
  std::string out = "Skin for " + player.GetName().to_string() + ": ";
  auto skin = player.GetSkin();
  int parts = static_cast<int>(player.GetSkinParts());
  if (skin) {
    out += "textures set (" + std::to_string(skin->value.size()) +
           " base64 chars, signature " +
           (skin->signature ? "present" : "missing") + ")";
  } else {
    out += "no textures on this profile";
  }
  out += "; parts mask = " + std::to_string(parts);
  return out;
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
skin_show(api::command::CommandSender sender, api::server::Server,
          api::command::ConsumedArgs) {
  auto player = sender.AsPlayer();
  if (!player) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Only a player can use /skin."));
    co_return 0;
  }
  sender.SendSystemMessage(
      api::text::TextComponent::Text(describe_skin(*player)));
  co_return 1;
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
skin_reload(api::command::CommandSender sender, api::server::Server,
            api::command::ConsumedArgs) {
  auto player = sender.AsPlayer();
  if (!player) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Only a player can use /skin reload."));
    co_return 0;
  }
  const std::string name = player->GetName().to_string();
  SkinData skin;
  if (!(co_await fetch_mojang_skin(name, skin))) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Could not fetch a Mojang skin for " + name +
        " (offline account or network error)."));
    co_return 0;
  }
  skin.parts = static_cast<int>(player->GetSkinParts()) & 0x7f;
  save_cache(name, skin);
  apply_skin(*player, skin);
  sender.SendSystemMessage(api::text::TextComponent::Text(
      "Fetched and applied the Mojang skin for " + name + "."));
  co_return 1;
}

static int parse_mask(std::string_view text) {
  if (text.empty()) {
    return -1;
  }
  int value = 0;
  for (char c : text) {
    if (c < '0' || c > '9') {
      return -1;
    }
    value = value * 10 + (c - '0');
    if (value > 127) {
      return -1;
    }
  }
  return value;
}

static wit::Task<std::expected<int32_t, api::command::CommandError>>
skin_parts(api::command::CommandSender sender, api::server::Server,
           api::command::ConsumedArgs args) {
  auto player = sender.AsPlayer();
  if (!player) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Only a player can use /skin parts."));
    co_return 0;
  }
  int mask = -1;
  api::command::Arg arg = args.GetValue("mask");
  if (const auto *simple =
          std::get_if<api::command::Arg::Simple>(&arg.variants)) {
    mask = parse_mask(simple->value.get_view());
  }
  if (mask < 0) {
    sender.SendSystemMessage(api::text::TextComponent::Text(
        "Usage: /skin parts <0-127> (bit 1 cape, 2 jacket, 4 left sleeve, "
        "8 right sleeve, 16 left leg, 32 right leg, 64 hat)."));
    co_return 0;
  }

  player->SetSkinParts(static_cast<api::player::SkinParts>(mask));

  /* Remember the choice in the cache, if we already have a texture cached. */
  const std::string name = player->GetName().to_string();
  SkinData cached;
  if (load_cache(name, cached)) {
    cached.parts = mask;
    save_cache(name, cached);
  }
  sender.SendSystemMessage(api::text::TextComponent::Text(
      "Skin parts mask set to " + std::to_string(mask) + "."));
  co_return 1;
}

/* ---- 3. Wiring it up ---- */

pumpkin::Metadata get_metadata() {
  static constexpr std::string_view permissions[] = {
      "fs.read.data", "fs.write.data", "http.outbound"};
  return {
      .name = "skin-http-cpp",
      .version = "0.1.0",
      .description = "Scenario: fetch Mojang skins over wasi:http and apply them (C++).",
      .permissions = permissions,
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  g_data_folder = context.GetDataFolder().to_string();
  log_info("[skin-http-cpp] data folder: " + g_data_folder);

  /* Permission for /skin, granted to everyone by default. */
  const bool ok = context
                      .RegisterPermission({
                          .node = wit::string::from_view("skin-http-cpp:use"),
                          .description =
                              wit::string::from_view("Allows using /skin"),
                          .default_ = {api::permission::PermissionDefault::Allow{}},
                          .children = {},
                      })
                      .has_value();
  if (!ok) {
    log_info("[skin-http-cpp] could not register permission");
    co_return {};
  }

  /* /skin, /skin reload, /skin parts <mask> */
  static constexpr std::string_view names[] = {"skin"};
  api::command::Command command(names, "Inspect or change your skin");
  pumpkin::execute_with_handler(command, skin_show);

  auto reload = api::command::CommandNode::Literal("reload");
  pumpkin::execute_with_handler(reload, skin_reload);
  command.Then(std::move(reload));

  auto parts = api::command::CommandNode::Literal("parts");
  auto mask = api::command::CommandNode::Argument(
      "mask", api::command::ArgumentType{api::command::ArgumentType::String{
                  api::command::StringType::kSingleWord}});
  pumpkin::execute_with_handler(mask, skin_parts);
  parts.Then(std::move(mask));
  command.Then(std::move(parts));

  co_await context.RegisterCommand(std::move(command),
                                   wit::string::from_view("skin-http-cpp:use"));

  /* blocking = true: the server waits for this handler before admitting the
     player, so our HTTP fetch + SetSkin happen before the player joins. */
  pumpkin::register_event(context, on_player_login,
                          api::event::EventType::kPlayerLogin,
                          api::event::EventPriority::kNormal, true);

  log_info("[skin-http-cpp] ready (/skin, /skin reload, /skin parts <n>)");
  co_return {};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
