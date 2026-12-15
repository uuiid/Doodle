# Doodle AI 客户端 mock 测试：替身与用例清单

## 1. 客户端侧（可派生）

- [ ] 目标类不再是 `final`（属生产改动，已获用户同意，并在汇报中单列）。
- [ ] `ai_client_base.h` 中需要的工厂是 `protected virtual`：`make_sender()` / `make_ip_sender()` / `make_download_sender()`；只把本次测试真正走到的那几个提升为虚即可。
- [ ] `src/test/test_<name>_client.h` 里定义 `test_<name>_client_t : public <name>_client`，**只覆写工厂**，不做其它行为改写。
- [ ] 是否需要覆写 `make_ip_sender()`：看 `submit_task` 里有没有 `get_ip_str()` 调用；没有就只需 `make_sender()`（提交/查询）与 `make_download_sender()`（下载）。
- [ ] 测试子类提供 `main_sender()` / `download_sender()` 之类的访问器，让用例能往规则表里塞响应。
- [ ] 用例通过 `make_client()` 等工厂每次新建客户端实例，避免用例间状态串味。

不要做的事：把替身对象赋给客户端的 public `sender_` 成员。`submit_task` / `query_task` 内会无条件 `sender_ = make_sender();`，赋值会被覆盖，请求直接走到真实网络（典型症状：返回“无效的令牌”等线上错误，而测试里根本没设 token）。

## 2. HTTP 侧（独立规则表替身）

- [ ] 新建**独立名字**的 sender 类：`test_<name>_request_sender`，不复用既有 `test_<other>_request_sender`。
- [ ] 规则表按 `method + 目标路径前缀` 匹配；命中后从 `std::deque<http_response_t>` 依次弹出；队列空则用 `fallback`。
- [ ] 提供 `add_rule(verb, target_prefix, deque<http_response_t>, fallback)` 这样的单一入口，用例里按接口逐个填规则。
- [ ] 路由文件是**新文件 + 新 URL**（如 `src/test/test_<name>_client_route.h`），用 `DOODLE_HTTP_FUN` / `DOODLE_HTTP_FUN_OVERRIDE(get)` / `DOODLE_HTTP_ROUTE("/api/doodle/test/<name>-client")` / `DOODLE_HTTP_FUN_END()` 声明；不要覆盖既有测试路由。
- [ ] 路由函数返回 `{ "<case>": {"pass": bool, "detail": str} }` 形态的 JSON，用例名用稳定的 snake_case。

## 3. 响应构造（最容易出错的地方）

- 走下载/取文件路径的响应**必须是 file 变体**：
  ```cpp
  http_response_t make_file_ok() {
    http_response_t l_res{};
    l_res.result_ = boost::beast::http::status::ok;
    l_res.body_   = http_file_body_t{.path_ = FSys::path{"mock-image.png"}};
    return l_res;
  }
  ```
  传默认 `http_response_t{}`（string 变体）给图片/文件 URL 规则，运行时会 `bad variant access`。
- 错误路径统一用小助手：`make_<name>_error(status)` 之类，避免每处手拼 status + body。
- 查询阶段的重试用例（500 / 502 / 504 等）用同一套规则表注入：同一 method + 前缀排多个预置响应即可模拟“先失败后成功”。
- b64 data-uri 用例需要**最小合法 PNG**：现场用 python 生成 base64 再粘进用例，不要凭记忆编造：
  ```python
  python -c "import base64,zlib,struct
  def png():
      raw=b'\\x00\\xff\\x00\\x00\\xff'
      def chunk(t,d):
          c=t+d
          return struct.pack('>I',len(d))+c+struct.pack('>I',zlib.crc32(c)&0xffffffff)
      idat=zlib.compress(raw,9)
      return (b'\\x89PNG\\r\\n\\x1a\\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',1,1,8,2,0,0,0))+chunk(b'IDAT',idat)+chunk(b'IEND',b''))
  print(base64.b64encode(png()).decode())"
  ```

## 4. 跑测与排障

顺序：`cmake_build(preset=debug_doodle)` → `kitsu_server_start(mode=local, port=50088)` → `curl` 本组 URL → `curl` 探活路由 → 回归其他组 → `kitsu_server_stop`。

- 本组输出为空、探活却 200：进程在该请求里崩了。`kitsu_server_status` 看退出码，`2147483651` = `0x80000003`（debugbreak）；随后二分用例定位。
- 断言失败但 `detail` 为空：把服务端原始响应体打进 `detail` 再跑，否则看不到真因（例如“无效的令牌”暴露了走到真实网络）。
- 汇总命令示例：
  ```bash
  curl -s -m 120 "http://127.0.0.1:50088/api/doodle/test/<name>-client" | python -c "import sys,json;d=json.load(sys.stdin);p=sum(1 for v in d.values() if isinstance(v,dict) and v.get('pass'));f={k:v.get('detail') for k,v in d.items() if isinstance(v,dict) and not v.get('pass')};print(f'{p}/{len([v for v in d.values() if isinstance(v,dict)])} pass', f)"
  ```
- 回归循环：
  ```bash
  for r in seedance2-client apipy-image-client http-sender; do echo "=== $r ==="; curl -s -m 240 "http://127.0.0.1:50088/api/doodle/test/$r" | python -c "import sys,json;d=json.load(sys.stdin);p=sum(1 for v in d.values() if isinstance(v,dict) and v.get('pass'));print(f'{p}/{len([v for v in d.values() if isinstance(v,dict)])} pass')"; done
  ```
  （路由名以仓库当前注册为准，跑之前先确认存在。）

## 5. 收尾检查

- [ ] 本组失败数 0，探活 200。
- [ ] 其他组回归全绿。
- [ ] `kitsu_server_stop` 已执行，没有遗留实例。
- [ ] 汇报结构：改了什么 → 原行为/新行为 → 实跑 N/N + 回归结果 → 测试暴露出的客户端实现问题。
