/*
 * Scenario 6 - Make HTTP requests from a plugin (C)
 *
 * The same plugin as scenarios/cpp/http_fetch.cpp, in C.
 *
 * In C there are no coroutines, so examples/common/http_c.h turns wasi:http
 * into an explicit state machine:
 *   - on_load() starts the first request with http_request_start() and
 *     returns its callback code (WAIT while the request is in flight)
 *   - the server calls on_load_callback() whenever a waitable is ready; we
 *     pass it to http_callback()
 *   - our done() function is called once per finished request
 *
 * Two requests run one after the other: GET then POST. The done function
 * starts the POST from the first call, and finishes on_load from the second.
 *
 * Build: see examples/Makefile (target build/scenarios/c/http_fetch.wasm)
 */
#include "pumpkin_api.h"
#include "../../common/http_c.h"

#include <stdio.h>
#include <string.h>

static void log_info(const char *message) {
  plugin_string_t text;
  plugin_string_dup(&text, message);
  pumpkin_plugin_logging_log(PUMPKIN_PLUGIN_LOGGING_LEVEL_INFO, &text);
  plugin_string_free(&text);
}

/* Stages: 0 = reading the GET result, 1 = reading the POST result. */
static plugin_callback_code_t on_http_done(int status, const char *body,
                                           size_t len, void *user) {
  int stage = (int)(intptr_t)user;
  char msg[256];
  snprintf(msg, sizeof(msg), "[http-fetch-c] stage=%d status=%d len=%zu",
           stage, status, len);
  log_info(msg);

  if (stage == 0) {
    if (status == 200) {
      char name[128];
      char id[128];
      if (json_find_string(body, len, "name", name, sizeof(name))) {
        char line[200];
        snprintf(line, sizeof(line), "[http-fetch-c] JSON name = %s", name);
        log_info(line);
      }
      if (json_find_string(body, len, "id", id, sizeof(id))) {
        char line[200];
        snprintf(line, sizeof(line), "[http-fetch-c] JSON id = %s", id);
        log_info(line);
      }
    } else {
      log_info("[http-fetch-c] GET did not return 200");
    }

    /* Start the POST. Return its callback code to the server. */
    static const char payload[] = "{\"hello\":\"from-pumpkin-c\"}";
    static const http_header_t headers[] = {
        {"accept", "application/json"},
        {"x-demo-plugin", "http-fetch-c"},
    };
    return http_request_start(
        HTTP_POST, "httpbin.org", "/anything", headers, 2, payload,
        sizeof(payload) - 1, on_http_done, (void *)(intptr_t)1);
  }

  /* stage == 1: the POST finished. */
  if (status == 200) {
    char data[256];
    if (json_find_string(body, len, "data", data, sizeof(data))) {
      char line[360];
      snprintf(line, sizeof(line), "[http-fetch-c] POST echoed data = %s",
               data);
      log_info(line);
    }
  } else {
    log_info("[http-fetch-c] POST failed or returned a non-200 status");
  }

  /* Loading still succeeds if the network is down. */
  pumpkin_plugin_enchantments_result_void_string_t ok = {0};
  ok.is_err = false;
  exports_plugin_on_load_return(ok);
  return PLUGIN_CALLBACK_CODE_EXIT;
}

static pumpkin_metadata_t get_metadata(void) {
  static const char *authors[] = {"Your Name"};
  /* Without "http.outbound" the server rejects every wasi:http call. */
  static const char *permissions[] = {"http.outbound"};
  pumpkin_metadata_t metadata = {
      .name = "http-fetch-c",
      .version = "0.1.0",
      .authors = authors,
      .authors_count = 1,
      .description = "Scenario: GET and POST over wasi:http (C).",
      .permissions = permissions,
      .permissions_count = 1,
  };
  return metadata;
}

static plugin_callback_code_t on_load(plugin_own_context_t context) {
  pumpkin_plugin_context_context_drop_own(context);
  log_info("[http-fetch-c] GET api.mojang.com ...");

  static const http_header_t headers[] = {
      {"accept", "application/json"},
  };
  return http_request_start(HTTP_GET, "api.mojang.com",
                            "/users/profiles/minecraft/Technoblade", headers,
                            1, NULL, 0, on_http_done,
                            (void *)(intptr_t)0);
}

/* The server calls this when the wait set from http_request_start is ready. */
static plugin_callback_code_t on_load_callback(plugin_event_t *event) {
  return http_callback(event);
}

REGISTER_PUMPKIN_PLUGIN(((pumpkin_plugin_t){
    .get_metadata = get_metadata,
    .on_load = on_load,
    .on_load_callback = on_load_callback,
}))
