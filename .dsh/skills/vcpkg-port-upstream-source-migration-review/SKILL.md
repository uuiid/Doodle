---
name: vcpkg-port-upstream-source-migration-review
description: Read-only review of whether a local vcpkg port (e.g. dnacalib under vcpkg_ports/) can be re-pointed at an upstream GitHub repo such as EpicGames/OpenRigLogic, producing a report of whether it is feasible, which call sites and CMake exports must change, plus risks and an ordered migration plan — use when asked "能不能把本地 port 改成指向上游仓库", "审查 vcpkg port 与上游仓库差异", or to compare a port's exported CMake targets with upstream target/install/export definitions.
whenToUse: Trigger when the user wants an assessment (not an edit) of swapping a local vcpkg port's source from a vendored/UE-plugin copy or a commented-out vcpkg_from_github to a real upstream GitHub repository, or asks what would break if a linked library such as dnacalib::dnacalib were replaced by upstream DNA/RigLogic targets.
---

# vcpkg port → upstream source migration review

Produces a decision-grade review: **current port facts → real exported targets → all in-repo call sites → upstream target/install/version comparison → verdict, change list, risks, order**. Default is **read-only**: do not edit the port, CMake files or sources unless the user explicitly asks for the change afterwards.

## Steps

### 1. Inventory the port (read every file, not just portfile)
1. If `esearch` with `foldersOnly=true` over the port root returns `total: 0`, that is normal — search by content instead: `esearch(pattern="vcpkg.json", path=<port root>, content=true)` to list ports, then `esearch(pattern="*", path=<one port dir>, content=true)` for its files.
2. Read each port file with `ops_inspect_local_file(path=...)` (relative to cwd):
   - `portfile.cmake` — note **every** source mechanism: active `vcpkg_from_github`, **commented-out** `vcpkg_from_github`, `file(COPY ...)` from a local path (e.g. `UE_ROOT`), `vcpkg_cmake_configure(SOURCE_PATH ...)`, `vcpkg_cmake_install`, `vcpkg_cmake_config_fixup`, and which `vcpkg-cmake*` helpers are used.
   - `vcpkg.json` — name, `version-semver`/`port-version`, dependencies, features, `supports`.
   - The port's own `CMakeLists.txt` (if the port supplies one) — `project(<name> VERSION x.y.z)`, target names, `SHARED`/`STATIC`, `install()`/`export()` rules, `PACKAGE_NAME`/`Config.cmake.in` name.
   - `Config.cmake.in` / `*-config.cmake.in`, `*.pc`, `*.cpp`/`*.h` shim files (e.g. a one-line `main.cpp` that merely includes a header), `usage` file.
   - `patches/**` — list them and say what each pins (include paths, target renames, install rules).
3. Record the "source of truth" table: declared version vs. actual sources (a port whose `vcpkg_from_github` is commented out and that `file(COPY)`s from a UE plugin builds **whatever is on disk**, so the declared version may be a fiction).

### 2. Establish the real exported targets from the installed tree
4. Find an installed copy with `esearch(pattern="<Header>.h", path=<repo root>)` (installed headers land under `*/vcpkg_installed/<triplet>/include/...`; older build trees such as a sibling `*_old` checkout often hold a complete install).
5. Read `<triplet>/share/<pkg>/<pkg>Config.cmake` and `<pkg>Targets.cmake` — the **only** authority for the consumed names: namespace + target (`dnacalib::dnacalib`), imported library type, `INTERFACE_INCLUDE_DIRECTORIES`, `INTERFACE_LINK_LIBRARIES`, `IMPORTED_CONFIGURATIONS`. Also check for `*Targets-<config>.cmake`, `*ConfigVersion.cmake`.
6. Confirm the public header paths actually used (`include/<pkg>/*.h`) and read the headers to see what API surface the repo depends on.

### 3. Locate every in-repo call site
7. `ops_grep` per file or small path beats giant glob lists — a large `glob` array silently skips most files (`file-limit`/`pattern` skip reasons, `matchedObserved=0`).
8. Search for: the consuming package name, the namespace-qualified target (`dnacalib::dnacalib`), `find_package(<pkg>)`, `#include <<pkg>/...>`, and also the **upstream candidate's** names (`RigLogic`, `rl4`, `dna::`, `DNACalib`) so a name clash is visible early.
   - `esearch(pattern="<pkg>", path=<root>, content=true)` for the whole tree;
   - `ops_grep(pattern="rl4|riglogic|dnac::|DNACalib", path=<modules dir>, outputMode="files_with_matches")` then `outputMode="content"` on the hits.
9. Expect noise: files under `build/**` (scan scripts), `*_old/**`, `vcpkg_ports/**` and third-party copies will dominate results. Classify hits into: real build links (`target_link_libraries`), build-only discovery (`find_package`/`vcpkg.json` dependency), source includes, and generated/scan artefacts to ignore.
10. Read the linking CMakeLists (e.g. `src/maya_plug/CMakeLists.txt`) and the source files that include the headers to know exactly which API symbols and which target name must survive.

### 4. Inspect the upstream candidate repository
11. Fetch raw files with `read_page(url="https://raw.githubusercontent.com/<org>/<repo>/main/<path>")`; if `web_fetch` fails, `read_page` with a `query` describing what you are looking for still returns the file.
12. A 404 on a guessed path is a guess error, not a missing feature: open the directory page (`https://github.com/<org>/<repo>/tree/main/<dir>`) first, then retry the real path (a top-level `cmake/` may only contain `cmake/install/...`).
13. Files to read and what to extract:
    - top-level `CMakeLists.txt` — `project()`, options and their defaults (float precision, python, tests), `add_subdirectory` list;
    - dependency/target definition files (e.g. `cmake/RLDependencies.cmake`) — every `add_library` name, library type, ALIAS/namespace, `target_link_libraries`, include dirs;
    - install/export machinery (e.g. `cmake/install/InstallLibrary.cmake`) — `install_library()` macro behaviour, export set, package config name, components, whether it sets `EXPORT`/`RUNTIME`/`ARCHIVE` destinations and generates `<pkg>Config.cmake` with the same namespace;
    - the subdirectory CMakeLists of the library you care about (e.g. `python/CMakeLists.txt` → `add_subdirectory(dna)`);
    - version headers (`include/.../version/Version.h`) and release notes for the version the repo must match.
14. Build the comparison table: port target name vs upstream target name; SHARED vs STATIC; header include root; config/package name; transitive deps; optional features the repo does not need (but must be able to disable — half floats, python wrappers, tests).
15. Cross-check with the engine/plugin copy that ships the same library (e.g. the UE plugin sources the current port copies). Read its `Version.h` / `.uplugin` version and the build script to see which upstream commit aligns with the local sources — a version mismatch is the main semantic risk.

### 5. Write the review
16. Output in this order:
    1. **Verdict** — feasible or not, and the one-line caveat ("yes, but it is not only a repository-URL change").
    2. **Current state** — table of port facts: source mechanism, version, build, real exported target, patches, installed config/targets evidence.
    3. **Call sites** — file:line for links, `find_package`, includes.
    4. **Upstream state** — table of targets, install/export story, deps, version.
    5. **Required changes** — itemised: `vcpkg.json` version/deps, `portfile.cmake` rewrite (uncomment `vcpkg_from_github`, `REF`+`SHA512`, drop `file(COPY ...)`/UE_ROOT, replace `SOURCE_PATH`, add `vcpkg_cmake_config_fixup` for the real package name), port-local `CMakeLists.txt`/patches disposition, call-site target/include rename, triplet/features.
    6. **Risks** — target rename build break, ABI/type changes across versions, SHARED-vs-static runtime, missing install/export upstream, transitive deps newly pulled, Windows/MSVC and triplet assumptions, python wrappers, and the cost of a full vcpkg rebuild (custom ports are built from source).
    7. **Order** — do it in this sequence: verify upstream builds standalone in a scratch tree → adapt port → fix call sites → rebuild → smoke test the consuming feature; keep the old port/vendored copy until the smoke test passes.
    8. **Open questions / unverified points** (e.g. file could not be fetched) stated plainly instead of guessed.
17. Finish with the explicit "not touching anything yet" statement unless the user asked for execution.

## Pitfalls

- **There is no `read` tool in this environment.** Reading a file with `read` fails as `unknown tool`; use `ops_inspect_local_file`.
- **`ops_glob` with a `path` filter often returns 0 matches** even though files exist (all skipped as `pattern`). Use `esearch` (content search) or `ops_grep` with a small path instead.
- **`esearch` with `foldersOnly=true` returns nothing** for directories that are not in its index; list a port's files with a plain content search, and list sibling ports via `pattern="vcpkg.json"`.
- **Huge `glob` arrays in `ops_grep`** report `scanComplete=false` and skip nearly all files; search directory-by-directory.
- **`web_fetch` on raw.githubusercontent can fail**; `read_page` with a query is the working substitute. Never invent upstream CMake targets from memory — fetch the file.
- **Guessed upstream paths 404** (e.g. `cmake/InstallLibrary.cmake`); always list the directory page first and use the real path (`cmake/install/InstallLibrary.cmake`).
- **Do not trust `vcpkg.json`'s version.** A commented-out `vcpkg_from_github` plus `file(COPY ... UE_ROOT ...)` means the real sources are local UE plugins at an arbitrary state; compare against the upstream tag/commit, not the manifest.
- **Do not trust the port's own `CMakeLists.txt` for the consumed name** — verify against the installed `share/<pkg>/<pkg>Targets.cmake`, because `vcpkg_cmake_config_fixup`/patches may rename or namespace it.
- **Search noise:** `build/**`, `*_old/**` and `vcpkg_ports/**` copies flood results; filter before concluding a symbol is used.
- **`esearch` with `path=<subdir>` can miss real references** (a `src/`-scoped search returned 0 while the root-scoped one returned hits); confirm with an independent `ops_grep` on the specific file.
- **Stay read-only.** The request is a review; changing the port without an explicit go-ahead is out of scope.

## Verification

- Every claim in the review cites a file (path, and line where relevant): port file, installed `Config/Targets.cmake`, call-site CMakeLists, upstream raw file.
- The exported target name in the report matches `share/<pkg>/<pkg>Targets.cmake`, and the number of call sites equals what a final `esearch`/`ops_grep` re-run reports for the target string.
- The upstream section names only targets/install macros actually seen in fetched files; anything unfetched is listed under "unverified".
- The report ends with a verdict, an ordered change list and an explicit statement that no files were modified.
