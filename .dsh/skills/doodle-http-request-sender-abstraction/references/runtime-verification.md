# Runtime verification chain

Compile success is only half the check — the sender bugs in the evidence (dangling coroutine reference, `unexpected body`, `stream truncated`) only show up when the route is actually exercised.

1. Build:
   - tool `cmake_build`, `preset=debug_doodle`, `timeoutMs=3600000`.
   - Expect `OK — build (exit 0, ...)`, no error diagnostics. Warm rebuild ~50–60 s.
2. Start a real instance:
   - tool `kitsu_server_start`, `mode=local`, `port=50088`.
   - Returns the exe (`E:\build\master\Ninja_debug\bin\doodle_kitsu_supplement_test.exe`), readiness probe, config path and cwd.
3. Exercise the route and probe liveness in one shell call:
   ```powershell
   curl.exe -s -m 240 "http://127.0.0.1:50088/api/doodle/test/http-sender"; Write-Host "`n--- alive ---"; curl.exe -s -o NUL -m 15 -w "%{http_code}`n" "http://127.0.0.1:50088/api/doodle/test/sql-shape"
   ```
   - Response is a JSON object keyed by case name (`http_flag`, `https_flag`, `https_sand_docs_file`, ...), each with `pass` and `detail`.
   - The second route must return `200`. A `000` there means the process exited — check `kitsu_server_status` for exit `3221225477` (`0xC0000005`).
4. Reading a partial failure:
   - A single case failing with `stream truncated` (foreign site) while sibling cases hitting the same page pass, is external-network flake: re-run the same command once. Do not weaken assertions or change code for it.
5. Stop the instance: tool `kitsu_server_stop` — it reports e.g. `kitsu-5 pid=... :50088 已停止`. Never leave it running after a failed run.

Done means: every key `pass: true` (evidence target: 8/8), liveness probe `200`, instance stopped.
