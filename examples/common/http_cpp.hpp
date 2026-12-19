/*
 * http_cpp.hpp - small wasi:http client helper for C++ plugins.
 *
 * Header-only. Include it next to pumpkin_api.hpp and the generated
 * wasihttp_cpp.h / wasihttp.cpp / wasihttp_component_type.o files.
 *
 * Example:
 *   auto res = co_await http::Get("api.mojang.com",
 *                                 "/users/profiles/minecraft/Technoblade");
 *   if (res.ok && res.status == 200) {
 *     // res.body is a std::string with the response body
 *   }
 *
 * IMPORTANT GOTCHA (learned on a live Pumpkin server):
 * A wasi:http request has a "trailers" future that the transport only starts
 * reading after the request has been sent. Start the send first:
 *
 *     auto sending = client::Send(std::move(req));
 *     co_await trailers_writer.write(...);
 *     auto response = co_await std::move(sending);
 *
 * If you co_await trailers_writer.write() *before* calling Send(), the write
 * blocks forever waiting for the transport to read it.
 */
#ifndef PUMPKIN_EXAMPLE_HTTP_CPP_HPP
#define PUMPKIN_EXAMPLE_HTTP_CPP_HPP

#include "pumpkin_api.hpp"
#include "wasihttp_cpp.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace http {

struct Header {
  std::string name;
  std::string value;
};

struct Response {
  bool ok = false;      // true when the request completed (any status code)
  int status = 0;       // HTTP status code, e.g. 200 or 404
  std::string body;
  std::vector<Header> headers;
  std::string error;    // set when ok == false
};

enum class Method { Get, Post, Put, Delete, Patch };

namespace detail {
inline wasi::http::types::Method make_method(Method method) {
  using M = wasi::http::types::Method;
  switch (method) {
  case Method::Get:
    return M{M::Get{}};
  case Method::Post:
    return M{M::Post{}};
  case Method::Put:
    return M{M::Put{}};
  case Method::Delete:
    return M{M::Delete{}};
  case Method::Patch:
    return M{M::Patch{}};
  }
  return M{M::Get{}};
}

inline void append_header(wasi::http::types::Fields &fields,
                          std::string_view name, std::string_view value) {
  if (name.empty()) {
    return;
  }
  (void)fields.Append(
      name, std::span<const uint8_t>(reinterpret_cast<const uint8_t *>(value.data()),
                                    value.size()));
}

inline void append_headers(wasi::http::types::Fields &fields,
                           const std::vector<Header> &headers) {
  for (const auto &header : headers) {
    append_header(fields, header.name, header.value);
  }
}
} // namespace detail

/*
 * Send one HTTPS request and wait for the complete response.
 * `headers` are added to the request; `body` is optional (used for POST/PUT).
 * Never throws; inspect Response::ok, status and error.
 */
inline wit::Task<Response> Request(Method method, std::string_view authority,
                                   std::string_view path,
                                   std::optional<std::string_view> body = std::nullopt,
                                   std::vector<Header> headers = {}) {
  using namespace wasi::http;
  using TrailersFuture =
      std::expected<std::optional<types::Fields>, types::ErrorCode>;
  using DoneFuture = std::expected<void, types::ErrorCode>;

  Response out;

  auto fields = types::Fields{};
  detail::append_header(fields, "user-agent", "pumpkin-plugin-example");
  if (body && method != Method::Get) {
    detail::append_header(fields, "content-type", "application/json");
  }
  detail::append_headers(fields, headers);

  auto [trailers_writer, trailers_reader] = wit::future_new<TrailersFuture>();

  std::optional<wit::StreamWriter<uint8_t>> body_writer;
  std::optional<wit::StreamReader<uint8_t>> body_reader;
  if (body) {
    auto [writer, reader] = wit::stream_new<uint8_t>();
    body_writer.emplace(std::move(writer));
    body_reader.emplace(std::move(reader));
  }

  std::optional<wit::StreamReader<uint8_t>> contents;
  if (body_reader) {
    contents.emplace(std::move(*body_reader));
  }

  auto [req, request_done] = types::Request::New(
      std::move(fields), std::move(contents), std::move(trailers_reader),
      std::nullopt);
  (void)request_done; /* dropped when it goes out of scope */

  (void)req.SetMethod(detail::make_method(method));
  (void)req.SetScheme(types::Scheme{types::Scheme::Https{}});
  (void)req.SetAuthority(authority);
  (void)req.SetPathWithQuery(std::optional<std::string_view>{path});

  /*
   * START THE SEND FIRST. The host transport only reads the request body
   * stream and trailers future once send() is running. If no body is used,
   * drop the body writer (none exists here) and write the empty trailers.
   */
  auto sending = client::Send(std::move(req));

  if (body_writer && body) {
    std::vector<uint8_t> bytes(body->begin(), body->end());
    (void)co_await body_writer->write_all(std::move(bytes));
    body_writer.reset(); /* drops writable: tells the server body is finished */
  }

  (void)co_await trailers_writer.write(
      TrailersFuture{std::optional<types::Fields>{}});

  auto response = co_await std::move(sending);
  if (!response) {
    out.error = "request failed (DNS, connection, TLS or denied by host)";
    co_return out;
  }

  auto &resp = *response;
  out.status = static_cast<int>(resp.GetStatusCode());

  auto resp_headers = resp.GetHeaders();
  auto copied = resp_headers.CopyAll();
  for (size_t i = 0; i < copied.size(); ++i) {
    const auto &entry = copied[i];
    const auto &name = std::get<0>(entry);
    const auto &value = std::get<1>(entry);
    std::string value_str;
    value_str.reserve(value.size());
    for (size_t j = 0; j < value.size(); ++j) {
      value_str.push_back(static_cast<char>(value[j]));
    }
    out.headers.push_back(Header{name.to_string(), std::move(value_str)});
  }

  auto [done_writer, done_reader] = wit::future_new<DoneFuture>();
  auto [body_stream, trailers] =
      types::Response::ConsumeBody(std::move(resp), std::move(done_reader));

  auto bytes = co_await body_stream.collect();
  auto trailer_result = co_await trailers;

  if (!trailer_result) {
    (void)co_await done_writer.write(
        std::unexpected<types::ErrorCode>{trailer_result.error()});
    out.error = "connection failed while reading the response body";
    co_return out;
  }

  (void)co_await done_writer.write(DoneFuture{});

  out.body.assign(bytes.begin(), bytes.end());
  out.ok = true;
  co_return out;
}

inline wit::Task<Response> Get(std::string_view authority, std::string_view path,
                               std::vector<Header> headers = {}) {
  co_return co_await Request(Method::Get, authority, path, std::nullopt,
                             std::move(headers));
}

inline wit::Task<Response> Post(std::string_view authority, std::string_view path,
                                std::string_view body,
                                std::vector<Header> headers = {}) {
  co_return co_await Request(Method::Post, authority, path, body,
                             std::move(headers));
}

/* ---------------- Tiny JSON helper (for simple flat objects) ---------------- */

/* Find "key": "value" in a JSON string and return the unescaped value. */
inline std::optional<std::string> json_string(std::string_view json,
                                              std::string_view key) {
  const std::string pattern = "\"" + std::string(key) + "\"";
  size_t pos = json.find(pattern);
  if (pos == std::string_view::npos) {
    return std::nullopt;
  }
  pos += pattern.size();
  while (pos < json.size() &&
         (json[pos] == ' ' || json[pos] == '\n' || json[pos] == '\r' ||
          json[pos] == '\t')) {
    ++pos;
  }
  if (pos >= json.size() || json[pos] != ':') {
    return std::nullopt;
  }
  ++pos;
  while (pos < json.size() &&
         (json[pos] == ' ' || json[pos] == '\n' || json[pos] == '\r' ||
          json[pos] == '\t')) {
    ++pos;
  }
  if (pos >= json.size() || json[pos] != '"') {
    return std::nullopt;
  }
  ++pos;

  std::string result;
  while (pos < json.size()) {
    char c = json[pos++];
    if (c == '"') {
      return result;
    }
    if (c == '\\' && pos < json.size()) {
      char esc = json[pos++];
      switch (esc) {
      case 'n':
        result.push_back('\n');
        break;
      case 'r':
        result.push_back('\r');
        break;
      case 't':
        result.push_back('\t');
        break;
      default:
        result.push_back(esc); /* \" \\ \/ */
        break;
      }
    } else {
      result.push_back(c);
    }
  }
  return std::nullopt;
}

} // namespace http

#endif
