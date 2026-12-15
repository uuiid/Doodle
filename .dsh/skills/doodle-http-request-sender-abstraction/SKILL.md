---
name: doodle-http-request-sender-abstraction
description: Builds and repairs the Doodle repo client-side HTTP request/response abstraction layer — src/doodle_lib/core/http_request.h/.cpp (std::variant bodies, boost::beast request_header/response_header, the http_response_body_type enum) and http_request_sender.h/.cpp (pure-virtual sender whose SSL mode comes from the URL given at construction, plus a beast implementation whose do_send is a boost::asio::awaitable coroutine dispatching on that enum), with a scripted_request_sender test double under src/doodle_lib/http_client/ — planning first when the layer is new, then writing/reworking files, registering them in CMakeLists target_sources, and verifying with cmake_build preset=debug_doodle plus a real kitsu run of /api/doodle/test/http-sender. Use when the user asks to 抽一层 HTTP 请求/响应抽象层, 加虚接口/sender 接口, body 用 std::variant 支持 string/json/file, 用枚举显式指定响应体类型, 或排查 sender 引发的 0xC0000005 崩溃.
whenToUse: Trigger on requests like "在 http_client_ssl 之上抽一层虚接口", "给 Doodle 加 HTTP 请求/响应抽象层", "body 用 std::variant 支持 json/file/string", "加一个可注入的 request sender + scripted 替身", "给 http_request_t 加枚举显式指定响应体类型", "http-sender 测试实跑崩溃/0xC0000005", "先给方案，我确认后再动手" for HTTP client work in the Doodle repo. Do not use it for adding a new backend client that inherits ai_client_base (use doodle-add-image-backend-client), for namespace flattening (doodle-http-namespace-flatten), for server-side route handlers (doodle-http-route-split-subclass), for adding the src/test C++ cases and the route entry (doodle-src-test-cpp-entry-hookup), or for a one-off feasibility study of mocking an existing client (doodle-mock-http-client-for-test).
---

# Doodle HTTP Request Sender Abstraction

Build, extend or repair the client-side HTTP abstraction layer in the Doodle repo: request/response value types plus an injectable sender virtual interface, on top of the existing `http_client_ssl`, **without rewriting the existing `read_and_write()` call sites**. When the layer is new the user wants a plan first and an explicit go-ahead before any file is written; when the layer already exists, go straight to the targeted edit and verify it by actually running it.

Repository root in the evidence: `E:\Doodle`. All relative paths below are relative to it.

## Steps

### Phase A — Survey the existing call surface (read-only)

1. Locate the existing client classes and URL parsing with `ops_grep`:
   - path `src/doodle_lib/core`, pattern `class DOODLELIB_API http_client|http_client\(std::string|parse_url`, limit ~30 (evidence: matches under `src/doodle_lib/core/http/`).
2. Count the legacy call surface: `ops_grep` path `src/doodle_lib/http_client`, pattern `read_and_write\(`. Evidence: **52 matches** (`kitsu_client.cpp` ~30, `ai_client_base.cpp` 2, `dingding_client.cpp` 3, rest per-backend clients).
3. Locate the CMake `target_sources` lists before editing anything: `ops_grep` path `src/doodle_lib/core`, pattern `target_sources|http_client_core.h`, then read `src/doodle_lib/core/CMakeLists.txt` (evidence: 57 lines, `.h` list and `.cpp` list as separate blocks).
4. When the layer already exists, read the current shape first instead of assuming it: `src/doodle_lib/core/http_request.h` (enum + `http_request_t` fields), `src/doodle_lib/core/http_request_sender.cpp` (both `do_send` overloads and every call site of the inner one), `src/test/test_http_sender.cpp`.

### Phase B — Write the proposal, change nothing (new layer only)

5. Reply with a plan and state explicitly that **this round no existing file is modified**. The plan must fix these design points (these are what the user confirmed):
   - **Legacy compatibility is a hard constraint**: ~52 `read_and_write()` calls exist, so the new interface must *wrap* the old template usage — do not rewrite call sites.
   - New files: `src/doodle_lib/core/http_request.h` / `.cpp`, `src/doodle_lib/core/http_request_sender.h` / `.cpp`, `src/doodle_lib/http_client/scripted_request_sender.h` / `.cpp`.
   - Request modelling: `http_file_body_t` (local file path only), body variant `std::variant<std::string, nlohmann::json, http_file_body_t>`, headers stored directly as `boost::beast::http::request_header<boost::beast::http::fields>` — never a hand-rolled header struct.
   - Response modelling: same variant treatment, status as `boost::beast::http::status`, headers as `boost::beast::http::response_header<boost::beast::http::fields>`.
   - **Do not store a full URL in the request struct.** The request carries only a relative `target_`; SSL vs non-SSL is decided once in the sender constructor from the URL passed to it.
   - Only local-file bodies; no streaming/large-file extension point.
   - Scope: the abstraction layer only.
6. Wait for the user's confirmation. Expect itemised corrections — apply them literally rather than re-arguing.

### Phase C — Implement

7. Split the work with `todo_write` (evidence: 3–4 todos — request types, sender interface/impl, scripted double, build).
8. Write `src/doodle_lib/core/http_request.h` — value types (full skeleton: `references/http-request-types.md`):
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
9. Write `src/doodle_lib/core/http_request.cpp` — `body_as_string()` (json → `dump()`, string → itself, file body → empty string) and the status helpers. `ok()` must be a status-range test, not a loose comparison (see Pitfalls).
10. Write `src/doodle_lib/core/http_request_sender.h` — `class DOODLELIB_API http_request_sender` with a virtual destructor and a pure-virtual send returning `boost::asio::awaitable<http_response_t>`; then the beast-backed concrete class: constructor takes the base URL only, gets the SSL context from `core_set::get_set().ctx_ptr` (assert non-null), creates the `http_client` / `http_client_ssl` once as a `std::variant<std::shared_ptr<...>, std::shared_ptr<...>>` member reused by every `send()`, and implements `is_ssl()` with `std::holds_alternative`. Forward-declare the client types and include `<variant>` / `<memory>`. Full sketch: `references/beast-request-sender-design.md`.
11. Add the response-body enum to `http_request.h` and dispatch on it inside `do_send` (exact code: `references/body-type-dispatch.md`):
    - `enum class http_response_body_type { string, json, file, empty };` plus the `DOODLE_JSON_SERIALIZE_ENUM_STRICT` mapping, and a matching `response_body_type_` field on `http_request_t` (default `json`). Append new enumerators at the end so the mapping stays complete.
    - `do_send` takes the enum as a parameter and selects `string_body` / `boost::beast::http::basic_json_body` / `file_body` / `empty_body` in a `switch`; no guessing, no fallback to JSON, and no leftover unused helper.
    - File bodies: write into `core_set::get_set().get_cache_root("http")` with the name `get_uuid_str()` + `in_request.response_file_extension_`. `get_cache_root(in_path)` already creates the directory — do not add another `exists` / `create_directories` pair.
    - Include `#include <doodle_lib/lib_warp/boost_fmt_beast.h>` — the header lives under `doodle_lib/lib_warp/`, not `doodle_core/lib_warp`.
    - Header forwarding: never assign the incoming `request_header` wholesale over the outgoing request (that clobbers method/target); copy the method and target explicitly and add every header with `insert(name(), value())`, not `set()`, so repeated names (two `Accept`, `Set-Cookie`) survive.
12. Write `src/doodle_lib/http_client/scripted_request_sender.h` / `.cpp` — subclass of `http_request_sender` replaying a pre-programmed `http_response_t` list and recording received requests.
13. Register both modules in CMake (`target_sources`): add `http_request.h` / `http_request_sender.h` to the header list of `src/doodle_lib/core/CMakeLists.txt` (after `http_client_proxy.h`) and `http_request.cpp` / `http_request_sender.cpp` to its source list; add `scripted_request_sender.cpp` (and `.h`) to `src/doodle_lib/http_client/CMakeLists.txt`.
14. Build: `cmake_build` with `preset=debug_doodle`, `timeoutMs=3600000`. Expect exit 0 with no error diagnostics (~50–60 s warm rebuild). Read the diagnostics before editing: an error that mentions an undefined `in_request` inside the inner `do_send` means the inner overload's signature `(ClientT&, RequestT in_req, http_response_body_type)` has no such parameter — thread the extra value through the parameter list and then fix **every** call site (evidence: 4 errors until both calls were updated).
15. Self-review before declaring done — `http_response_t::ok()`, `body_as_string()`, and whether an earlier edit silently dropped lines you added (the evidence lost `create_directories` this way). Fix and rebuild with the same `cmake_build` call.
16. Verify at runtime, not just at compile time (exact commands in `references/runtime-verification.md`): `kitsu_server_start` (`mode=local`, `port=50088`) → `curl.exe -s -m 240 "http://127.0.0.1:50088/api/doodle/test/http-sender"` → probe an unrelated route (e.g. `/api/doodle/test/sql-shape` with `curl.exe -s -o NUL -w "%{http_code}"`) → `kitsu_server_stop`. If a single foreign-network case fails with e.g. `stream truncated` while sibling cases on the same page pass, re-run once instead of changing assertions.
17. Report each file touched, the struct/interface signatures, the CMake edits, the build result and the run result (per-key `pass`).

### Phase D — Coroutine parameter lifetime (do_send)

18. Declare `do_send` as `template <typename ClientT, typename RequestT> boost::asio::awaitable<http_response_t> do_send(ClientT& in_client, RequestT in_req, ...)` — the request is taken **by value**, nothing else. The caller passes `std::move(l_req)`.
19. When a crash appears at runtime while the build is green, diagnose with the run tools before touching code: `kitsu_server_status` shows the instance exited with **exit 3221225477** (`0xC0000005`, access violation), and an unrelated route returning `000` proves the process died rather than the route being silent. That signature means a dangling reference, not a network/port problem. Details: `references/coroutine-parameter-lifetime.md`.
20. Fix by lifetime, not by moving harder: a coroutine frame stores reference parameters as references only, so `RequestT&` or `RequestT&&` + `std::move` both leave the frame pointing at the caller's temporary/local `l_req`, which is destroyed when the ordinary function returns — before the coroutine resumes. Construct the request and `co_await do_send(...)` in the same coroutine stack frame, and keep the coroutine (`co_return co_await do_send(...)`); changing `co_return co_await` to `return` is a different change that must be judged by a run, not by the compiler.

## Pitfalls

- **`do_send` taking the request by reference.** `RequestT&` / `RequestT&&` compile fine and crash at run time (`0xC0000005`), because the coroutine frame only stores the reference. Take it by value and pass `std::move(l_req)`.
- **Trusting a green build for coroutine code.** Compile success says nothing about frame lifetime; always end with a real `http-sender` run plus an unrelated-route probe.
- **Rewriting the 52 `read_and_write()` call sites.** The abstraction wraps/composes the existing template; legacy clients keep compiling untouched.
- **Storing the full URL in the request struct.** The request holds a relative `target_`; host/scheme/SSL come from the sender's constructor URL.
- **Custom header structs.** Use `boost::beast::http::request_header` / `response_header` directly.
- **Header forwarding with a whole-object assignment or `set()`.** Assigning the header clobbers method/target; `set()` drops duplicate names. Use `insert(name(), value())`.
- **Re-adding directory creation around `get_cache_root`.** It already does `exists` + `create_directories`.
- **Guessing the response body type / always using `basic_json_body`.** That yields `beast.http:4 unexpected body` on real HTML pages; the caller must pick string/json/file/empty explicitly via `http_response_body_type`.
- **Wrong include path.** `boost_fmt_beast.h` is `<doodle_lib/lib_warp/boost_fmt_beast.h>`.
- **Over-designing the file body.** Local paths only this round.
- **Putting `scripted_request_sender` in `core/`.** It belongs in `src/doodle_lib/http_client/`.
- **`ok()` as a loose comparison** (`result_ < status::multiple_choices` alone). Use `error_.empty() && result_ >= status::ok && result_ < status::multiple_choices`, and make `body_as_string()` handle json/string/file explicitly.
- **Forgetting one of the four CMake lines.** `.h` and `.cpp` of each new file go into its own module's `target_sources`; a missing `.cpp` fails at link time.
- **Writing files before the user confirms** (new layer). Phase B is plan-only.
- **Leaving the kitsu instance running** after a failed run. Always `kitsu_server_stop`.

## Verification

- `ops_grep` count of `read_and_write(` is unchanged (52 before and after).
- `git status` / diff shows only the expected new files plus the module `CMakeLists.txt` edits; each new `.h` / `.cpp` appears exactly once in its module's `target_sources`.
- `cmake_build` with `preset=debug_doodle` returns exit 0 with no error diagnostics — after the initial implementation, after any self-review fix, and after the coroutine-signature change.
- `kitsu_server_start(mode=local, port=50088)` succeeds, `curl /api/doodle/test/http-sender` returns every key with `pass: true`, the unrelated-route probe returns `200`, and `kitsu_server_stop` then reports the instance stopped.
- `kitsu_server_status` never shows exit `322122477`/`3221225477`; `0xC0000005` is treated as "not fixed" and sent back to Phase D.
- Interface self-check: request carries no full URL; the sender constructor takes the URL, pulls the SSL context from `core_set`, reuses the member client, and decides SSL via `holds_alternative`; `scripted_request_sender` derives from the pure-virtual interface and is constructible in a test.

## References

- `references/http-request-types.md` — full `http_request.h` skeleton, includes, enum mapping.
- `references/beast-request-sender-design.md` — sender interface, constructor, `variant` client members, `is_ssl()`.
- `references/body-type-dispatch.md` — enum-driven `do_send` dispatch, file-body branch, header forwarding rules.
- `references/coroutine-parameter-lifetime.md` — why `RequestT` must be by value and how the `0xC0000005` diagnosis works.
- `references/runtime-verification.md` — build → start → curl → probe → stop command chain and result reading.
