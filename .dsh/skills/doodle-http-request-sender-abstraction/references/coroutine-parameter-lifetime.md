# Coroutine parameter lifetime in do_send

`do_send` is a `boost::asio::awaitable` coroutine. Its request parameter must be taken **by value**:

```cpp
template <typename ClientT, typename RequestT>
boost::asio::awaitable<http_response_t> do_send(
    ClientT& in_client, RequestT in_req, http_response_body_type in_response_body_type,
    std::string_view in_response_file_extension
);
```

Caller:

```cpp
// inside the sender's send() coroutine — construct and co_await in the same frame
boost::beast::http::request<...> l_req{...};
...
co_return co_await do_send(in_client, std::move(l_req), in_request.response_body_type_, in_request.response_file_extension_);
```

## Why `RequestT&` / `RequestT&&` is wrong

- A coroutine frame stores reference parameters as **references only** — it does not copy the pointee.
- `l_req` is a temporary/local of the caller's ordinary frame (or of the enclosing coroutine). When `do_send(...)` **returns** the awaitable, the call expression that owned the temporary finishes and it is destroyed — before the coroutine resumes.
- The resumed coroutine then touches memory that has already been released → access violation `0xC0000005` at run time.
- `std::move` does not help: an rvalue reference parameter is still a reference in the frame; passing by value is what copies/moves the object into the frame.

Corollary: construct the request and `co_await do_send(...)` in the same coroutine stack frame, and keep the call a coroutine (`co_return co_await do_send(...)`). Whether replacing `co_return co_await f()` with `return f()` is safe is a separate question (the awaiter / double-return convention differs) and must be judged by an actual run, not by a green build.

## Symptom and diagnosis

What it looks like:

- Build is green; `/api/doodle/test/http-sender` hangs or the connection returns `000`.
- An unrelated route (e.g. `/api/doodle/test/sql-shape`) also returns `000` → the process is gone, not the route.
- `kitsu_server_status` reports the instance exited with **exit 3221225477** = `0xC0000005` (access violation).

Interpretation: dangling reference in the coroutine (request object destroyed), *not* a network, timeout or port problem. Also make sure an earlier user/self-driven experiment (e.g. rewriting `co_return co_await` into `return`) is reverted and re-tested before blaming the intrinsic code, and restore the user's own version of the file when the investigation ends.

After the fix, re-run the full chain in `runtime-verification.md`; `0xC0000005` means not fixed.
