---
name: doodle-http-request-sender-abstraction
description: Introduces a new client-side HTTP request/response abstraction layer in the Doodle repo (src/doodle_lib/core/http_request.h/.cpp with std::variant bodies and boost::beast request_header/response_header, plus a pure-virtual http_request_sender.h/.cpp whose SSL mode comes from the URL given at construction, and a scripted_request_sender test double under src/doodle_lib/http_client/) — plan first and get user confirmation, then write the files, add every new .h and .cpp to its module CMakeLists target_sources and verify with cmake_build preset=debug_doodle. Use when the user asks to 抽一层 HTTP 请求/响应抽象层, 在 http_client_ssl 上加虚接口/sender 接口, 支持 body 是 string/json/文件, 保存 request_header/response_header, 按 URL 动态选 SSL, 或要一个可脚本化的 scripted_request_sender 测试替身.
whenToUse: Trigger on requests like "在 http_client_ssl 之上抽一层虚接口", "给 Doodle 加 HTTP 请求/响应抽象层", "body 用 std::variant 支持 json/file/string", "加一个可注入的 request sender + scripted 替身", "先给方案，我确认后再动手" for HTTP client work in the Doodle repo. Do not use it for adding a new backend client that inherits ai_client_base (use doodle-add-image-backend-client), for namespace flattening (doodle-http-namespace-flatten), for server-side route handlers (doodle-http-route-split-subclass), or for a one-off feasibility study of mocking an existing client (doodle-mock-http-client-for-test).
---

# Doodle HTTP Request Sender Abstraction

Add a client-side HTTP abstraction layer in the Doodle repo: request/response value types plus an injectable sender virtual interface, on top of the existing `http_client_ssl`, **without touching the existing `read_and_write()` call sites**. The user wants a plan first and an explicit go-ahead before any file is written.

Repository root in the evidence: `E:\Doodle`. All paths below are relative to it.

## Steps

### Phase A — Survey the existing call surface (read-only)

1. Locate the existing client classes and URL parsing with `ops_grep`:
   - path `src/doodle_lib/core`, pattern `class DOODLELIB_API http_client|http_client\(std::string|parse_url`, limit ~30. Evidence showed matches in `src/doodle_lib/core/http/http_functi…` (i.e. the `http_client` / `http_client_ssl` headers under `src/doodle_lib/core/http/`).
2. Count the legacy call surface with `ops_grep`:
   - path `src/doodle_lib/http_client`, pattern `read_and_write\(`.
   - Evidence: **52 matches** (`matchedTotal=52`), mostly `kitsu_client.cpp` (~30), plus `ai_client_base.cpp` (2), `dingding_client.cpp` (3) and a few per-backend clients.
3. Locate the CMake `target_sources` lists before editing anything:
   - path `src/doodle_lib/core`, pattern `target_sources|http_client_core.h`.
   - Then read the file(s) with `ops_inspect_local_file` (evidence: `src/doodle_lib/core/CMakeLists.txt`, 57 lines, `.h` list and `.cpp` list as separate blocks).

### Phase B — Write the proposal, change nothing

4. Reply with a plan and state explicitly that **this round no existing file is modified**. The plan must fix these design points (these are what the user later confirmed):
   - **Legacy compatibility is a hard constraint**: because there are ~52 `read_and_write()` calls, the new interface must be able to *wrap* the old template usage — do not rewrite the call sites.
   - New files: `src/doodle_lib/core/http_request.h` / `.cpp` (value types), `src/doodle_lib/core/http_request_sender.h` / `.cpp` (pure virtual interface + beast implementation), `src/doodle_lib/http_client/scripted_request_sender.h` / `.cpp` (test double, lives in the client module).
   - Request modelling: a `http_file_body_t` (local file path only), a body variant `std::variant<std::string, nlohmann::json, http_file_body_t>`, headers stored directly as `boost::beast::http::request_header<boost::beast::http::fields>` — never a hand-rolled header struct.
   - Response modelling: same body variant treatment, `404`-style status kept as `boost::beast::http::status`, headers as `boost::beast::http::response_header<boost::beast::http::fields>`.
   - **Do not store a full URL in the request struct.** The request only carries a relative `target_`; SSL vs non-SSL is decided once in the sender implementation's constructor from the URL passed to it.
   - Only local-file bodies; do not pre-build an extension point for large/streamed files (memory bytes + filename is just a string).
   - Scope: this round builds the abstraction layer only, nothing else.
5. Wait for the user's confirmation. Expect itemised corrections — apply them literally rather than re-arguing (evidence: user trimmed the plan down to five decisions in turn 14).

### Phase C — Implement

6. Split the work with `todo_write` (evidence: 3–4 todos — request types, sender interface/impl, scripted double, build).
7. Write `src/doodle_lib/core/http_request.h` — request/response value types:
   ```cpp
   namespace doodle::http {
   struct http_file_body_t { FSys::path path_; };
   using http_body_variant_t = std::variant<std::string, nlohmann::json, http_file_body_t>;

   struct http_request_t {
     boost::beast::http::verb method_{boost::beast::http::verb::get};
     std::string target_{};                                  // relative path; host comes from the sender
     http_body_variant_t body_{std::string{}};
     boost::beast::http::request_header<boost::beast::http::fields> header_{};
     std::chrono::seconds timeout_{};
   };

   struct http_response_t {
     http_body_variant_t body_{std::string{}};
     boost::beast::http::status result_{};
     boost::beast::http::response_header<boost::beast::http::fields> header_{};
     std::string error_{};
     bool ok() const;
     std::string body_as_string() const;
   };
   }
   ```
   (Includes seen in evidence: `doodle_core/configure/static_value.h`, `doodle_core/doodle_core_fwd.h`, `doodle_lib/doodle_lib_fwd.h`, `<boost/beast/http.hpp>`, `<chrono>`, `<cstdint>`, `<nlohmann/json.hpp>`, `<string>`, `<variant>`, `<vector>`.)
8. Write `src/doodle_lib/core/http_request.cpp` — implement `body_as_string()` (json → `dump()`, string → itself, file body → empty string) and the status helpers. Get `ok()` right the first time: it must be a status-range test, not a loose comparison (see Pitfalls).
9. Write `src/doodle_lib/core/http_request_sender.h` — `class DOODLELIB_API http_request_sender` with a virtual destructor and a pure-virtual send method returning `boost::asio::awaitable<http_response_t>`; then the beast-backed concrete class whose constructor takes the base URL, parses it (`parse_url` / the existing `http_client*` helpers) and stores an `ssl::context` only when the scheme says https. Use `<boost/asio/awaitable.hpp>`, `<boost/asio/ssl/context.hpp>`, `<memory>`, `<string>`.
10. Write `src/doodle_lib/core/http_request_sender.cpp` — build the beast request from `http_request_t` (copy `header_`, set method/target, serialise the variant body: string/json as-is, file body read from `path_`), run the existing client core, and map the reply back into `http_response_t` (status, `response_header`, body variant, error text). Evidence includes `doodle_core/exception/exception.h`, `doodle_lib/core/http/json_body.h`, `doodle_lib/core/http_client_core.h`, `doodle_lib/logger/logger.h`, `<boost/beast/core/file_base.hpp>`.
11. Write `src/doodle_lib/http_client/scripted_request_sender.h` / `.cpp` — a subclass of `http_request_sender` that replays a pre-programmed list of `http_response_t` and records the requests it received, for use by client tests.
12. Register both modules in CMake (`target_sources`):
    - `src/doodle_lib/core/CMakeLists.txt`: add `http_request.h` and `http_request_sender.h` to the header list (right after `http_client_proxy.h`), and `http_request.cpp` and `http_request_sender.cpp` to the source list (right after `http_client_proxy.cpp`).
    - `src/doodle_lib/http_client/CMakeLists.txt`: add `scripted_request_sender.cpp` (evidence placed it right after `ai_client_factory.cpp`); add the `.h` there too — **missing the `.cpp` causes link errors, missing the `.h` breaks IDE/index consistency**.
13. Build: `cmake_build` with `preset=debug_doodle`, `timeoutMs=3600000`. Expect exit 0 with no error diagnostics (first pass took ~60 s, rebuild ~20 s).
14. Self-review the new code before declaring done — specifically `http_response_t::ok()` and `http_request_t::body_as_string()` (this is exactly where the evidence found logic gaps after the first green build). Fix and rebuild with the same `cmake_build` call.
15. Report: list each new file, its struct/interface signatures, the two CMakeLists edits, and both build results.

## Pitfalls

- **Rewriting the 52 `read_and_write()` call sites.** Do not. The abstraction must wrap/compose the existing template, so the legacy clients keep compiling untouched.
- **Storing the full URL in the request struct.** The user explicitly rejected it: the request holds a relative `target_`; host/scheme/SSL are fixed by the URL given to the sender at construction.
- **Custom header structs.** Headers must be `boost::beast::http::request_header` / `response_header` directly.
- **Over-designing the file body.** Only local file paths this round; do not add streaming/large-file extension points ("memory bytes + filename is just a string").
- **Putting `scripted_request_sender` in `core/`.** It belongs in `src/doodle_lib/http_client/`.
- **`ok()` written as `result_ < status::multiple_choices` only or similar loose check** — that is the bug the evidence caught after the first successful build. Use `error_.empty() && result_ >= boost::beast::http::status::ok && result_ < boost::beast::http::status::multiple_choices`, and make `body_as_string()` handle json (`dump()`), string, and the file-body alternative explicitly.
- **Forgetting one of the four CMake lines.** Both `.h` and `.cpp` of a new file must go into the `target_sources` of its own module; forgetting the `.cpp` fails at link time.
- **Starting to write files before the user confirms.** Phase B is plan-only; the user's itemised corrections in the evidence changed several design points.

## Verification

- `ops_grep` numbers recorded: 52 `read_and_write(` matches before the change, and they are still 52 afterwards (no legacy call site rewritten).
- `git status` / diff shows only: 4 new files under `src/doodle_lib/core/` + 2 new files under `src/doodle_lib/http_client/` + 2 modified `CMakeLists.txt`.
- Each new `.h` and `.cpp` appears exactly once in the matching module's `target_sources`.
- `cmake_build` with `preset=debug_doodle` returns exit 0 with no error diagnostics, both after the initial implementation and after the `ok()` / `body_as_string()` fix.
- Quick interface self-check answering: request carries no full URL; sender constructor takes the URL and decides SSL; `scripted_request_sender` derives from the pure-virtual interface and can be constructed in a test.
