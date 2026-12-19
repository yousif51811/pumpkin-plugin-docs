/*
 * Scenario 6 - Make HTTP requests from a plugin (C++)
 *
 * Uses the wasi:http client to:
 *   1. GET a small JSON document (Mojang's public name -> UUID lookup)
 *   2. read one field out of the JSON
 *   3. POST a JSON body with an extra header to httpbin.org and print what
 *      the server echoed back
 *
 * Requirements:
 *   - metadata permission "http.outbound" (the server denies wasi:http
 *     without it; there is no per-domain allowlist on the host side)
 *   - the helper header examples/common/http_cpp.hpp
 *   - the vendored bindings in vendor/wasihttp/cpp/ linked in
 *     (scripts/verify.sh and examples/Makefile add them automatically for
 *     examples that include http_cpp.hpp)
 *
 * Watch the server console/log after the plugin loads: results are logged
 * as "[http-fetch-cpp] ...". GET and POST run one after the other, so the
 * plugin only finishes loading when both are done.
 *
 * Build: see examples/Makefile (target build/scenarios/cpp/http_fetch.wasm)
 */
#include "pumpkin_api.hpp"
#include "../../common/http_cpp.hpp"

#include <string>
#include <string_view>

namespace api = pumpkin::plugin;

static void log_info(const std::string &message) {
  api::logging::Log(api::logging::Level::kInfo, std::string_view{message});
}

pumpkin::Metadata get_metadata() {
  /* Without "http.outbound" the server rejects every wasi:http call. */
  static constexpr std::string_view permissions[] = {"http.outbound"};
  return {
      .name = "http-fetch-cpp",
      .version = "0.1.0",
      .description = "Scenario: GET and POST over wasi:http (C++).",
      .permissions = permissions,
  };
}

wit::Task<std::expected<void, wit::string>> on_load(api::context::Context) {
  /* ---- 1. GET JSON, then pull "name" out of it ---- */
  log_info("[http-fetch-cpp] GET api.mojang.com ...");
  auto profile = co_await http::Get(
      "api.mojang.com", "/users/profiles/minecraft/Technoblade",
      {http::Header{"accept", "application/json"}});

  if (!profile.ok) {
    /* Network error, DNS failure, TLS problem or host denied the request. */
    log_info("[http-fetch-cpp] GET failed: " + profile.error);
  } else if (profile.status != 200) {
    log_info("[http-fetch-cpp] GET returned HTTP " +
             std::to_string(profile.status) + ": " + profile.body);
  } else {
    log_info("[http-fetch-cpp] GET ok, body length = " +
             std::to_string(profile.body.size()));
    if (auto name = http::json_string(profile.body, "name")) {
      log_info("[http-fetch-cpp] JSON name = " + *name);
    }
    if (auto id = http::json_string(profile.body, "id")) {
      log_info("[http-fetch-cpp] JSON id = " + *id);
    }
  }

  /* ---- 2. POST a JSON body with a custom header ---- */
  log_info("[http-fetch-cpp] POST httpbin.org ...");
  auto echo = co_await http::Post(
      "httpbin.org", "/anything",
      R"({"hello":"from-pumpkin-cpp"})",
      {http::Header{"x-demo-plugin", "http-fetch-cpp"}});

  if (!echo.ok) {
    log_info("[http-fetch-cpp] POST failed: " + echo.error);
  } else if (echo.status != 200) {
    log_info("[http-fetch-cpp] POST returned HTTP " +
             std::to_string(echo.status));
  } else {
    log_info("[http-fetch-cpp] POST ok, response headers = " +
             std::to_string(echo.headers.size()));
    for (const auto &header : echo.headers) {
      if (header.name == "content-type") {
        log_info("[http-fetch-cpp] POST content-type = " + header.value);
      }
    }
    /* httpbin echoes our request body as a string in the "data" field. */
    if (auto data = http::json_string(echo.body, "data")) {
      log_info("[http-fetch-cpp] POST echoed data = " + *data);
    }
  }

  /* Loading still succeeds if the network is down. */
  co_return std::expected<void, wit::string>{};
}

REGISTER_PUMPKIN_PLUGIN({
    .get_metadata = get_metadata,
    .on_load = on_load,
})
