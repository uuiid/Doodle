# Building a minimal Alembic reader on Windows (MSVC + vcpkg)

Use this when `abcecho` cannot give you the numbers and you need your own dumper.

1. Find the vcpkg tree that actually contains Alembic, using **absolute** paths (relative `../master/...` style paths resolved to nothing):
   ```bash
   ls <VCPKG_ROOT>/vcpkg_installed/x64-windows/include | head
   ls <VCPKG_ROOT>/vcpkg_installed/x64-windows/lib | grep -iE "alembic|imath|openexr|iex|hdf5|zlib|libssl|libcrypto"
   ```
   Expect `Alembic.lib`, `Iex-*`, `Imath-*`, `OpenEXR-*`, `hdf5.lib`, `zlib.lib`, `libssl.lib`, `libcrypto.lib`.
2. Locate `vcvars64.bat` / `vcvarsall.bat` (e.g. under `Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/`).
3. Write `build.bat` with **separate** vcpkg variables — never `set LIB=`:
   ```bat
   @echo off
   call "<VS>/VC/Auxiliary/Build/vcvarsall.bat" x64 >nul
   set VCPKG_INC=<VCPKG_ROOT>\vcpkg_installed\x64-windows\include
   set VCPKG_LIB=<VCPKG_ROOT>\vcpkg_installed\x64-windows\lib
   cl /std:c++17 /EHsc /MD /I"%VCPKG_INC%" main.cpp /link /LIBPATH:"%VCPKG_LIB%" Alembic.lib ...
   ```
   Why: `set LIB=%VCPKG_LIB%` overwrites the MSVC library path and the link fails with
   `LINK : fatal error LNK1104: cannot open file 'msvcprt.lib'`.
   Diagnose by writing a `probe.bat` that calls vcvars then `echo LIB=%LIB%` — if it is only your vcpkg path, that is the bug.
4. Do not try to "fix" the link by pushing the vcvars directory onto `PATH` only; the `LIB`/`INCLUDE` environment from vcvars is what the linker needs.
5. Run through a `run.bat` that calls vcvars, prepends `<VCPKG_ROOT>/vcpkg_installed/x64-windows/bin` to `PATH`, and then invokes the exe — DLLs (`Alembic.dll`, OpenEXR, HDF5, zlib) live there.
6. A separate `dump.bat` that just sets `PATH` and calls `abcread.exe %1` makes side-by-side dumps of several `.abc` files cheap.
7. If the project's own CMake preset uses an ABI-prefixed namespace, mirror it in the standalone compile with the same `alembic` define (e.g. `-DAlembic_NS=v12`) and the same CRT (`/MD`), otherwise you get missing-symbol link errors instead of a clean run.

Common compile errors and what they mean:

| Error | Cause | Fix |
|---|---|---|
| `C2665` no overloaded function could convert all the argument types (IArchive ctor) | constructing `IArchive` from a path or from a reader plus policy | get the archive object from `AbcCoreFactory::IFactory::getArchive(path)`; `include <Alembic/AbcCoreOgawa/All.h>` for Ogawa-only files |
| `C2653`/`C2065` `'AbcCoreFactory' is not a class or namespace name` | namespace not visible | use the fully qualified `Alembic::AbcCoreFactory::IFactory`, no ad-hoc namespace alias |
| `C2228` left of `.size` must have class/struct/union | `getKnots()->get()` etc. return proxies, not containers | hold the array in an `ArraySamplePtr` / copied `std::vector` first |
| `C7732` expected an expression before `']'` | indexing the proxy directly | same as above |
| `C4473` / printf mismatch | format/argument count drift after edits | print scalars one per line while debugging |
| `LNK1104 cannot open file 'msvcprt.lib'` | `LIB` clobbered by `set LIB=<vcpkg>` | keep `VCPKG_LIB`, call vcvars first |
| `'abcread.exe' is not recognized` in run.bat | the previous build failed, nothing was produced | check the compile log, not just the run |

`apply_patch` reminders: a patch must start with `*** Begin Patch`; a bare `@@` diff is rejected with `Invalid patch at line 1`.
