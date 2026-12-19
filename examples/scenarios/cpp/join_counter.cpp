/*
 * Scenario 4 - Count joins and remember them (C++)
 *
 * Counts how many times players have joined the server and stores the number
 * in the plugin's private data folder, so it survives restarts.
 * Shows:
 *   - declaring file permissions in the metadata
 *   - finding the plugin's data folder
 *   - plain C file I/O inside a plugin
 *
 * The file ends up at plugins/data/join-counter-cpp/joins.txt
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/join_counter.wasm)
 */
#include "pumpkin_api.hpp"
#include <cstdio>
#include <string>

namespace api = pumpkin::plugin;

static int g_joins = 0;
static std::string g_count_path;

static void load_count() {
  if (FILE *file = std::fopen(g_count_path.c_str(), "r")) {
    if (std::fscanf(file, "%d", &g_joins) != 1) {
      g_joins = 0;
    }
    std::fclose(file);
  }
}

static void save_count() {
  if (FILE *file = std::fopen(g_count_path.c_str(), "w")) {
    std::fprintf(file, "%d\n", g_joins);
    std::fclose(file);
  }
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context context) {
  /* The folder is created by the server: plugins/data/<plugin name>/ */
  g_count_path = context.GetDataFolder().to_string() + "/joins.txt";
  load_count();

  std::string message = "[join-counter-cpp] joins so far: " + std::to_string(g_joins);
  api::logging::Log(api::logging::Level::kInfo, message);

  pumpkin::register_event(context, [](api::server::Server,
                                      const api::event::Event &event) -> wit::Task<void> {
    const api::event::Event borrowed{wit::ResourceImportBase{
        static_cast<int32_t>(reinterpret_cast<uintptr_t>(&event))}};
    auto join = borrowed.GetPlayerJoin();
    if (!join) {
      co_return;
    }
    ++g_joins;
    save_count();
    std::string text = "You are visitor #" + std::to_string(g_joins) + "!";
    join->player.SendSystemMessage(api::text::TextComponent::Text(text), false);
    co_return;
  }, api::event::EventType::kPlayerJoin, api::event::EventPriority::kNormal, false);

  co_return {};
}

pumpkin::Metadata get_metadata() {
  /* Without these two lines the server blocks file access. */
  static constexpr std::string_view permissions[] = {"fs.read.data", "fs.write.data"};
  return {
      .name = "join-counter-cpp",
      .version = "0.1.0",
      .description = "Scenario: counts joins and saves the number (C++).",
      .permissions = permissions,
  };
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
