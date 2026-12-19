/*
 * http_c.h - small wasi:http client helper for C plugins.
 *
 * C has no coroutines, so this header is an explicit state machine. You start
 * a request from an export handler, return PLUGIN_CALLBACK_CODE_WAIT(set) when
 * it pauses, and pass each event to http_callback() from the matching
 * *_callback function. When the request is finished, your done() function is
 * called once and its plugin_callback_code_t return value is passed back to
 * the server (for example: finish your export with exports_plugin_*_return()
 * and return PLUGIN_CALLBACK_CODE_EXIT).
 *
 * Only ONE request may be in flight at a time per plugin. For a second
 * concurrent request, either finish the first, or copy this file and make
 * the state struct dynamic per request.
 *
 * Example:
 *   static plugin_callback_code_t my_done(int status, const char *body,
 *                                         size_t len, void *user) {
 *     // use status/body, call exports_..._return(), cleanup ...
 *     return PLUGIN_CALLBACK_CODE_EXIT;
 *   }
 *   // inside on_load:
 *   return http_request_start(HTTP_GET, "api.mojang.com",
 *                             "/users/profiles/minecraft/Technoblade",
 *                             NULL, 0, NULL, 0, my_done, NULL);
 *
 *   // in the export's callback:
 *   static plugin_callback_code_t on_load_callback(plugin_event_t *event) {
 *     return http_callback(event);
 *   }
 *
 * IMPORTANT: never call the blocking waitable_set_wait loop directly inside an
 * export handler. It deadlocks the plugin task. Always return WAIT(set), as
 * this helper does.
 */
#ifndef PUMPKIN_EXAMPLE_HTTP_C_H
#define PUMPKIN_EXAMPLE_HTTP_C_H

#include "pumpkin_api.h"
#include "wasihttp.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
  HTTP_GET = 0,
  HTTP_POST,
  HTTP_PUT,
  HTTP_DELETE,
  HTTP_PATCH,
} http_method_t;

typedef struct {
  const char *name;
  const char *value;
} http_header_t;

/* Called once when the request finishes. `body` is NUL-terminated and only
 * valid during this call; copy it if you need to keep it. status == -1 means
 * the request never produced an HTTP response (network error, denied, ...).
 */
typedef plugin_callback_code_t (*http_done_fn)(int status, const char *body,
                                               size_t len, void *user);

enum {
  HG_IDLE = 0,
  HG_SEND_BODY,
  HG_TRAILERS,
  HG_WAIT_SEND,
  HG_READ_BODY,
  HG_READ_TRAILERS,
  HG_DONE_WRITE,
};

enum {
  HG_WAIT_NONE = 0,
  HG_WAIT_BODY_WRITE,
  HG_WAIT_TRAILERS_WRITE,
  HG_WAIT_SUBTASK,
  HG_WAIT_BODY_READ,
  HG_WAIT_TRAILERS_READ,
  HG_WAIT_DONE_WRITE,
};

static struct {
  int state;
  int wait_kind;
  int wait_result;
  bool have_result;

  http_done_fn done;
  void *user;
  wasihttp_waitable_set_t set;

  char *authority;
  char *path;
  char *body;
  size_t body_len;
  size_t body_offset;

  wasi_http_types_own_fields_t headers;
  bool have_headers;

  wasi_http_types_future_result_option_own_trailers_error_code_t
      req_trailers_reader;
  wasi_http_types_future_result_option_own_trailers_error_code_t
      req_trailers_writer;
  bool have_req_trailers_reader;
  bool have_req_trailers_writer;

  wasi_http_types_stream_u8_t body_reader;
  wasi_http_types_stream_u8_t body_writer;
  bool have_body_reader;
  bool have_body_writer;

  wasi_http_types_tuple2_own_request_future_result_void_error_code_t rq;
  bool have_req_future;
  bool send_pending;
  uint32_t send_handle;
  wasi_http_types_own_request_t request_handle;
  bool have_request_handle;

  wasi_http_client_result_own_response_error_code_t resp;

  wasi_http_types_future_result_void_error_code_t done_writer;
  bool have_done_writer;

  wasi_http_types_stream_u8_t body_stream;
  bool have_body_stream;

  wasi_http_types_future_result_option_own_trailers_error_code_t resp_trailers;
  bool have_resp_trailers;
  wasi_http_types_result_option_own_trailers_error_code_t trailers;

  int status;
  char *resp_body;
  size_t resp_len;
  size_t resp_cap;
} g_hg;

static bool hg_append(char **buf, size_t *len, size_t *cap, const char *data,
                      size_t n) {
  if (*len + n + 1 > *cap) {
    size_t next = (*cap == 0) ? 1024 : *cap;
    while (next < *len + n + 1) next *= 2;
    char *grown = (char *)realloc(*buf, next);
    if (!grown) return false;
    *buf = grown;
    *cap = next;
  }
  memcpy(*buf + *len, data, n);
  *len += n;
  (*buf)[*len] = '\0';
  return true;
}

static char *hg_strdup(const char *s) {
  if (!s) s = "";
  size_t n = strlen(s);
  char *copy = (char *)malloc(n + 1);
  if (!copy) return NULL;
  memcpy(copy, s, n + 1);
  return copy;
}

static bool hg_add_header(wasi_http_types_own_fields_t fields,
                          const char *name, const char *value) {
  wasihttp_string_t n, v;
  wasihttp_string_dup(&n, name ? name : "");
  wasihttp_string_dup(&v, value ? value : "");
  wasi_http_types_field_name_t field_name = n;
  wasi_http_types_field_value_t field_value = {
      .ptr = v.ptr, .len = v.len};
  wasi_http_types_header_error_t err;
  memset(&err, 0, sizeof(err));
  bool ok = wasi_http_types_method_fields_append(
      wasi_http_types_borrow_fields(fields), &field_name, &field_value, &err);
  wasihttp_string_free(&n);
  wasihttp_string_free(&v);
  return ok;
}

static plugin_callback_code_t hg_finish(int status) {
  http_done_fn done = g_hg.done;
  void *user = g_hg.user;
  char *body = g_hg.resp_body;
  size_t len = g_hg.resp_len;

  if (g_hg.have_req_trailers_writer)
    wasi_http_types_future_result_option_own_trailers_error_code_drop_writable(
        g_hg.req_trailers_writer);
  if (g_hg.have_req_trailers_reader)
    wasi_http_types_future_result_option_own_trailers_error_code_drop_readable(
        g_hg.req_trailers_reader);
  if (g_hg.have_req_future)
    wasi_http_types_future_result_void_error_code_drop_readable(g_hg.rq.f1);
  if (g_hg.have_request_handle)
    wasi_http_types_request_drop_own(g_hg.request_handle);
  if (g_hg.send_pending) {
    wasihttp_subtask_cancel(g_hg.send_handle);
    wasihttp_subtask_drop(g_hg.send_handle);
  }
  if (g_hg.have_done_writer)
    wasi_http_types_future_result_void_error_code_drop_writable(
        g_hg.done_writer);
  if (g_hg.have_body_stream)
    wasi_http_types_stream_u8_drop_readable(g_hg.body_stream);
  if (g_hg.have_resp_trailers)
    wasi_http_types_future_result_option_own_trailers_error_code_drop_readable(
        g_hg.resp_trailers);
  if (g_hg.have_body_writer)
    wasi_http_types_stream_u8_drop_writable(g_hg.body_writer);
  if (g_hg.have_body_reader)
    wasi_http_types_stream_u8_drop_readable(g_hg.body_reader);
  if (g_hg.have_headers)
    wasi_http_types_fields_drop_own(g_hg.headers);
  if (g_hg.resp.is_err)
    wasi_http_client_result_own_response_error_code_free(&g_hg.resp);
  if (g_hg.set) wasihttp_waitable_set_drop(g_hg.set);

  free(g_hg.authority);
  free(g_hg.path);
  free(g_hg.body);
  memset(&g_hg, 0, sizeof(g_hg));

  plugin_callback_code_t code = done(status, body ? body : "", len, user);
  free(body);
  return code;
}

/* Convert the send result into the response body stream. Sets up the state
 * for HG_READ_BODY; on error calls done() and returns its callback code. */
static plugin_callback_code_t hg_after_send(int send_status) {
  if (WASIHTTP_SUBTASK_STATE(send_status) != WASIHTTP_SUBTASK_RETURNED)
    return hg_finish(-1);
  if (g_hg.resp.is_err) return hg_finish(-1);

  wasi_http_types_own_response_t response = g_hg.resp.val.ok;
  g_hg.status = (int)wasi_http_types_method_response_get_status_code(
      wasi_http_types_borrow_response(response));

  wasi_http_types_future_result_void_error_code_writer_t done_writer = 0;
  wasi_http_types_future_result_void_error_code_t done_reader =
      wasi_http_types_future_result_void_error_code_new(&done_writer);
  g_hg.done_writer = done_writer;
  g_hg.have_done_writer = true;

  wasi_http_types_tuple2_stream_u8_future_result_option_own_trailers_error_code_t
      pair;
  wasi_http_types_static_response_consume_body(response, done_reader, &pair);
  g_hg.body_stream = pair.f0;
  g_hg.have_body_stream = true;
  g_hg.resp_trailers = pair.f1;
  g_hg.have_resp_trailers = true;
  g_hg.state = HG_READ_BODY;
  return (plugin_callback_code_t)-1; /* sentinel: keep advancing */
}

static plugin_callback_code_t hg_advance(void) {
  for (;;) {
    switch (g_hg.state) {
    case HG_SEND_BODY: {
      while (g_hg.body_offset < g_hg.body_len) {
        wasihttp_waitable_status_t s;
        if (g_hg.have_result) {
          s = (wasihttp_waitable_status_t)g_hg.wait_result;
          g_hg.have_result = false;
        } else {
          s = wasi_http_types_stream_u8_write(
              g_hg.body_writer,
              (const uint8_t *)(g_hg.body + g_hg.body_offset),
              g_hg.body_len - g_hg.body_offset);
        }
        if (s == WASIHTTP_WAITABLE_STATUS_BLOCKED) {
          wasihttp_waitable_join(g_hg.body_writer, g_hg.set);
          g_hg.wait_kind = HG_WAIT_BODY_WRITE;
          return PLUGIN_CALLBACK_CODE_WAIT(g_hg.set);
        }
        uint32_t state = s & 0xf;
        uint32_t amount = s >> 4;
        if (state == WASIHTTP_WAITABLE_COMPLETED) {
          g_hg.body_offset += amount;
          if (amount == 0) break;
          continue;
        }
        /* DROPPED or CANCELLED: stop trying to write the rest. */
        g_hg.body_offset = g_hg.body_len;
        break;
      }
      wasi_http_types_stream_u8_drop_writable(g_hg.body_writer);
      g_hg.have_body_writer = false;
      g_hg.state = HG_TRAILERS;
      break;
    }
    case HG_TRAILERS: {
      if (!g_hg.have_result) {
        wasi_http_types_result_option_own_trailers_error_code_t none;
        memset(&none, 0, sizeof(none));
        none.is_err = false;
        none.val.ok.is_some = false;
        wasihttp_waitable_status_t s =
            wasi_http_types_future_result_option_own_trailers_error_code_write(
                g_hg.req_trailers_writer, &none);
        if (s == WASIHTTP_WAITABLE_STATUS_BLOCKED) {
          wasihttp_waitable_join(g_hg.req_trailers_writer, g_hg.set);
          g_hg.wait_kind = HG_WAIT_TRAILERS_WRITE;
          return PLUGIN_CALLBACK_CODE_WAIT(g_hg.set);
        }
        g_hg.wait_result = (int)s;
      }
      if ((g_hg.wait_result & 0xf) != WASIHTTP_WAITABLE_COMPLETED)
        return hg_finish(-1);
      g_hg.have_result = false;
      wasi_http_types_future_result_option_own_trailers_error_code_drop_writable(
          g_hg.req_trailers_writer);
      g_hg.have_req_trailers_writer = false;
      g_hg.state = HG_WAIT_SEND;
      break;
    }
    case HG_WAIT_SEND: {
      if (g_hg.send_pending) {
        wasihttp_waitable_join(g_hg.send_handle, g_hg.set);
        g_hg.wait_kind = HG_WAIT_SUBTASK;
        return PLUGIN_CALLBACK_CODE_WAIT(g_hg.set);
      }
      plugin_callback_code_t next = hg_after_send(g_hg.wait_result);
      if (next != (plugin_callback_code_t)-1) return next;
      break;
    }
    case HG_READ_BODY: {
      uint8_t chunk[2048];
      for (;;) {
        wasihttp_waitable_status_t s;
        if (g_hg.have_result) {
          s = (wasihttp_waitable_status_t)g_hg.wait_result;
          g_hg.have_result = false;
        } else {
          s = wasi_http_types_stream_u8_read(g_hg.body_stream, chunk,
                                             sizeof(chunk));
        }
        if (s == WASIHTTP_WAITABLE_STATUS_BLOCKED) {
          wasihttp_waitable_join(g_hg.body_stream, g_hg.set);
          g_hg.wait_kind = HG_WAIT_BODY_READ;
          return PLUGIN_CALLBACK_CODE_WAIT(g_hg.set);
        }
        uint32_t state = s & 0xf;
        uint32_t amount = s >> 4;
        if (amount > 0) {
          if (!hg_append(&g_hg.resp_body, &g_hg.resp_len, &g_hg.resp_cap,
                         (const char *)chunk, amount))
            return hg_finish(-1);
          continue;
        }
        if (state == WASIHTTP_WAITABLE_DROPPED) break;
        return hg_finish(-1);
      }
      wasi_http_types_stream_u8_drop_readable(g_hg.body_stream);
      g_hg.have_body_stream = false;
      g_hg.state = HG_READ_TRAILERS;
      break;
    }
    case HG_READ_TRAILERS: {
      wasihttp_waitable_status_t s;
      if (g_hg.have_result) {
        s = (wasihttp_waitable_status_t)g_hg.wait_result;
        g_hg.have_result = false;
      } else {
        s = wasi_http_types_future_result_option_own_trailers_error_code_read(
            g_hg.resp_trailers, &g_hg.trailers);
      }
      if (s == WASIHTTP_WAITABLE_STATUS_BLOCKED) {
        wasihttp_waitable_join(g_hg.resp_trailers, g_hg.set);
        g_hg.wait_kind = HG_WAIT_TRAILERS_READ;
        return PLUGIN_CALLBACK_CODE_WAIT(g_hg.set);
      }
      if ((s & 0xf) != WASIHTTP_WAITABLE_COMPLETED) return hg_finish(-1);
      wasi_http_types_future_result_option_own_trailers_error_code_drop_readable(
          g_hg.resp_trailers);
      g_hg.have_resp_trailers = false;
      if (g_hg.trailers.is_err) return hg_finish(-1);
      if (g_hg.trailers.val.ok.is_some)
        wasi_http_types_fields_drop_own(g_hg.trailers.val.ok.val);
      g_hg.state = HG_DONE_WRITE;
      break;
    }
    case HG_DONE_WRITE: {
      wasihttp_waitable_status_t s;
      if (g_hg.have_result) {
        s = (wasihttp_waitable_status_t)g_hg.wait_result;
        g_hg.have_result = false;
      } else {
        wasi_http_types_result_void_error_code_t ok;
        memset(&ok, 0, sizeof(ok));
        ok.is_err = false;
        s = wasi_http_types_future_result_void_error_code_write(
            g_hg.done_writer, &ok);
      }
      if (s == WASIHTTP_WAITABLE_STATUS_BLOCKED) {
        wasihttp_waitable_join(g_hg.done_writer, g_hg.set);
        g_hg.wait_kind = HG_WAIT_DONE_WRITE;
        return PLUGIN_CALLBACK_CODE_WAIT(g_hg.set);
      }
      wasi_http_types_future_result_void_error_code_drop_writable(
          g_hg.done_writer);
      g_hg.have_done_writer = false;
      return hg_finish(g_hg.status);
    }
    default:
      return PLUGIN_CALLBACK_CODE_EXIT;
    }
  }
}

/*
 * Start a request. `headers` may be NULL when header_count is 0. `body` may be
 * NULL when body_len is 0. Call it from an export handler and return its
 * result; call http_callback(event) from the matching *_callback export.
 */
static plugin_callback_code_t http_request_start(
    http_method_t method, const char *authority, const char *path,
    const http_header_t *headers, size_t header_count, const char *body,
    size_t body_len, http_done_fn done, void *user) {
  if (!done) return PLUGIN_CALLBACK_CODE_EXIT;
  if (g_hg.state != HG_IDLE) return PLUGIN_CALLBACK_CODE_EXIT;

  memset(&g_hg, 0, sizeof(g_hg));
  g_hg.done = done;
  g_hg.user = user;
  g_hg.authority = hg_strdup(authority);
  g_hg.path = hg_strdup(path);
  if (!g_hg.authority || !g_hg.path) return hg_finish(-1);
  if (body && body_len > 0) {
    g_hg.body = (char *)malloc(body_len + 1);
    if (!g_hg.body) return hg_finish(-1);
    memcpy(g_hg.body, body, body_len);
    g_hg.body[body_len] = '\0';
    g_hg.body_len = body_len;
  }

  g_hg.set = wasihttp_waitable_set_new();
  g_hg.headers = wasi_http_types_constructor_fields();
  g_hg.have_headers = true;
  if (!hg_add_header(g_hg.headers, "user-agent", "pumpkin-plugin-example") ||
      (method != HTTP_GET && g_hg.body_len > 0 &&
       !hg_add_header(g_hg.headers, "content-type", "application/json")))
    return hg_finish(-1);
  for (size_t i = 0; i < header_count; ++i) {
    if (!hg_add_header(g_hg.headers, headers[i].name, headers[i].value))
      return hg_finish(-1);
  }

  wasi_http_types_future_result_option_own_trailers_error_code_writer_t
      trailers_writer = 0;
  g_hg.req_trailers_reader =
      wasi_http_types_future_result_option_own_trailers_error_code_new(
          &trailers_writer);
  g_hg.req_trailers_writer = trailers_writer;
  g_hg.have_req_trailers_reader = true;
  g_hg.have_req_trailers_writer = true;

  if (g_hg.body_len > 0) {
    g_hg.body_reader = wasi_http_types_stream_u8_new(&g_hg.body_writer);
    g_hg.have_body_reader = true;
    g_hg.have_body_writer = true;
  }

  wasi_http_types_stream_u8_t contents = g_hg.body_reader;
  wasi_http_types_static_request_new(
      g_hg.headers, g_hg.body_len > 0 ? &contents : NULL,
      g_hg.req_trailers_reader, NULL, &g_hg.rq);
  g_hg.have_headers = false;
  g_hg.have_body_reader = false;
  g_hg.have_req_trailers_reader = false;
  g_hg.have_req_future = true;
  g_hg.request_handle = g_hg.rq.f0;

  wasi_http_types_method_t m;
  memset(&m, 0, sizeof(m));
  switch (method) {
  case HTTP_POST:
    m.tag = WASI_HTTP_TYPES_METHOD_POST;
    break;
  case HTTP_PUT:
    m.tag = WASI_HTTP_TYPES_METHOD_PUT;
    break;
  case HTTP_DELETE:
    m.tag = WASI_HTTP_TYPES_METHOD_DELETE;
    break;
  case HTTP_PATCH:
    m.tag = WASI_HTTP_TYPES_METHOD_PATCH;
    break;
  case HTTP_GET:
  default:
    m.tag = WASI_HTTP_TYPES_METHOD_GET;
    break;
  }
  if (!wasi_http_types_method_request_set_method(
          wasi_http_types_borrow_request(g_hg.request_handle), &m))
    return hg_finish(-1);

  wasi_http_types_scheme_t scheme;
  memset(&scheme, 0, sizeof(scheme));
  scheme.tag = WASI_HTTP_TYPES_SCHEME_HTTPS;

  if (!wasi_http_types_method_request_set_scheme(
          wasi_http_types_borrow_request(g_hg.request_handle), &scheme))
    return hg_finish(-1);

  wasihttp_string_t s;
  wasihttp_string_dup(&s, g_hg.authority);
  bool ok = wasi_http_types_method_request_set_authority(
      wasi_http_types_borrow_request(g_hg.request_handle), &s);
  wasihttp_string_free(&s);
  if (!ok) return hg_finish(-1);

  wasihttp_string_dup(&s, g_hg.path);
  ok = wasi_http_types_method_request_set_path_with_query(
      wasi_http_types_borrow_request(g_hg.request_handle), &s);
  wasihttp_string_free(&s);
  if (!ok) return hg_finish(-1);

  /* Send starts the transport. Do NOT wait for the subtask here: we still
   * need to feed the body and resolve the request trailers future first. */
  wasihttp_subtask_status_t st = wasi_http_client_send(
      g_hg.request_handle, &g_hg.resp);
  g_hg.have_request_handle = false;
  g_hg.wait_result = (int)st;
  if (WASIHTTP_SUBTASK_STATE(st) != WASIHTTP_SUBTASK_RETURNED) {
    g_hg.send_pending = true;
    g_hg.send_handle = WASIHTTP_SUBTASK_HANDLE(st);
  }

  g_hg.state = g_hg.body_len > 0 ? HG_SEND_BODY : HG_TRAILERS;
  return hg_advance();
}

/* Pass the plugin_event_t from your export's *_callback function. */
static plugin_callback_code_t http_callback(const plugin_event_t *event) {
  uint32_t handle = event->waitable;
  wasihttp_waitable_join(handle, 0);
  if (g_hg.wait_kind == HG_WAIT_SUBTASK) {
    wasihttp_subtask_drop(handle);
    g_hg.wait_kind = HG_WAIT_NONE;
    g_hg.send_pending = false;
    g_hg.wait_result = (int)event->code;
    return hg_advance();
  }
  g_hg.wait_kind = HG_WAIT_NONE;
  g_hg.wait_result = (int)event->code;
  g_hg.have_result = true;
  return hg_advance();
}

/* ---------------- Tiny JSON helper (for simple flat objects) ---------------- */

/* Find "key": "value" in a JSON string; copy value into out (NUL-terminated). */
static bool json_find_string(const char *json, size_t json_len, const char *key,
                             char *out, size_t out_cap) {
  if (!json || !key || !out || out_cap == 0) return false;
  out[0] = '\0';
  size_t key_len = strlen(key);
  size_t i = 0;
  while (i + key_len + 2 <= json_len) {
    if (json[i] == '"' && memcmp(json + i + 1, key, key_len) == 0 &&
        json[i + 1 + key_len] == '"') {
      size_t p = i + key_len + 2;
      while (p < json_len && (json[p] == ' ' || json[p] == '\t' ||
                              json[p] == '\n' || json[p] == '\r'))
        p++;
      if (p >= json_len || json[p] != ':') {
        i++;
        continue;
      }
      p++;
      while (p < json_len && (json[p] == ' ' || json[p] == '\t' ||
                              json[p] == '\n' || json[p] == '\r'))
        p++;
      if (p >= json_len || json[p] != '"') {
        i++;
        continue;
      }
      p++;
      size_t out_len = 0;
      while (p < json_len) {
        char c = json[p++];
        if (c == '"') {
          out[out_len] = '\0';
          return true;
        }
        if (c == '\\' && p < json_len) {
          char esc = json[p++];
          if (esc == 'n') c = '\n';
          else if (esc == 'r') c = '\r';
          else if (esc == 't') c = '\t';
          else c = esc; /* \" \\ \/ */
        }
        if (out_len + 1 < out_cap) out[out_len++] = c;
      }
      out[out_len] = '\0';
      return true;
    }
    i++;
  }
  return false;
}

#endif
