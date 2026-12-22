# Build PANOPTICON on Windows

Use x64 Visual Studio Developer PowerShell with MSVC, the Windows SDK, CMake 3.24 or newer, and Ninja. Extract `panopticon-dependency-source.zip` and follow its README to build the Qt 6.12.1 static SDK and JasPer 4.2.9. PANOPTICON uses Qt Base and Qt SVG. The SDK also includes Qt Image Formats and points CMake to JasPer for its JPEG 2000 plugin.

## Configure and build

From the application source directory, point `$qt` and `$jasper` at the installed x64 build outputs. Use the vendored [stb headers](third_party/stb) for the shared UI code.

```powershell
$qt = 'C:/path/to/static-qt-sdk'
$jasper = 'C:/path/to/jasper-sdk'
$stb = (Resolve-Path -LiteralPath 'third_party/stb').Path
cmake -S sources/FERRUM/COMPLETE/panopticon -B build/onefile -G Ninja `
  -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded `
  -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF `
  -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF `
  "-DCMAKE_PREFIX_PATH=$qt" `
  "-DQt6_DIR=$qt/lib/cmake/Qt6" `
  "-DJASPER_INCLUDE_DIR=$jasper/include" `
  "-DJASPER_LIBRARY_RELEASE=$jasper/lib/jasper.lib" `
  "-DJASPER_LIBRARIES=$jasper/lib/jasper.lib" `
  "-DARMISTICE_STB_INCLUDE_DIR=$stb" `
  -DPANOPTICON_STATIC=ON `
  -DARMISTICE_PORTABLE_DEFAULT=ON `
  -DARMISTICE_CORE_RESOURCE_PROFILE=EXTERNAL `
  -DARMISTICE_CANONICAL_PATH_FALLBACK=OFF `
  -DARMISTICE_PUBLISH_ARTIFACTS=OFF `
  -DARMISTICE_PUBLIC_BUILD_PATHS=ON `
  -DARMISTICE_MIND=OFF `
  -DARMISTICE_DIFFUSION=OFF `
  -DBUILD_TESTING=ON
cmake --build build/onefile
ctest --test-dir build/onefile --output-on-failure --no-tests=error
```

The EXTERNAL profile uses the bundled UI assets. The static build produces `build/onefile/panopticon.exe`. Run it from a writable folder for portable settings and logs.

PANOPTICON reads system counters through Windows. NVIDIA telemetry uses the driver's `nvidia-smi.exe` in the Windows system directory when present.

## Windows CI checks

GitHub Actions builds with x64 MSVC and the shared Qt 6.8.3 SDK with Qt SVG
and Qt Image Formats, then runs every registered CTest test. The static
Qt 6.12.1 procedure above covers the one-file release profile.

To match CI locally, point `$qt` at the shared SDK, use `build/ci` throughout,
set `-DPANOPTICON_STATIC=OFF` and omit `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`,
along with the `JASPER_*` arguments.
Add `$qt/bin` to `PATH` before running `ctest`.

## Desktop fonts and testing

The executable includes Inter, Cinzel Bold and JetBrains Mono Regular. Their SIL Open Font License notices are in [the font directory](sources/FERRUM/CORE/resources/fonts). The Windows icon is embedded in the executable. Keep `ARMISTICE_QA_HOOKS=OFF` for distribution. Local developers can enable it for automated captures and interaction tests.
