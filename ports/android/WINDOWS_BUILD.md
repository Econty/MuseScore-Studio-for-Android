# Native Windows preview build (v2026.12.63)

This is the shared native OpenGL ES editor adapted for Windows x86-64. It is not the official Qt desktop app. The Android and Linux release tag remains unchanged.

## Build prerequisites

- Windows 10/11 x86-64; LLVM-MinGW targeting x86_64-w64-windows-gnu (UCRT, POSIX threads; tested Clang 23.1.4, LLVM revision 7a941dfb2877a0b8cf30323fefa85ad019e0b0f5), CMake, Ninja and Python 3.
- Android NDK r27c (27.2.12479018). Only host-safe API declarations are used. The Android libraries and Java runtime are not used.
- SDL2 2.32.10 MinGW x86_64 SDK (https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10).
- A native MSYS2 UCRT64 dependency prefix with ANGLE, EGL/GLES headers, OpenAL Soft, stb and zlib-ng-compat. Tested packages: angleproject 2.1.r25748.890b5d8f-6; egl-headers 1.5.r284.3ae2b7c-1; gles-headers 3.2.r1065.7fc154c-1; openal 1.25.2-1; stb r2216.f1c79c0-2; zlib-ng-compat 2.3.3-5; gcc-libs 16.2.0-8 and associated UCRT64 runtime libraries. Use matching x86-64 binaries, import libraries and headers. Sources and packaging recipes: https://github.com/msys2/MINGW-packages and https://repo.msys2.org/mingw/sources/. LLVM-MinGW distribution: https://github.com/mstorsjo/llvm-mingw. See the bundled notices and dependencies' licenses.

Use short ASCII-only paths for toolchains and the checkout; some Windows Ninja versions misinterpret non-ASCII dependency paths and repeatedly rebuild unchanged objects.

## Configure and build (PowerShell, from repository root)

Set these paths to your installations:

```powershell
$llvm = 'C:/build-tools/llvm-mingw'
$ndk = 'C:/Android/Sdk/ndk/27.2.12479018'
$deps = 'C:/build-tools/ucrt64'
$sdl = 'C:/build-tools/SDL2-2.32.10/x86_64-w64-mingw32'
$headers = 'C:/build-tools/host-ndk-headers'
$build = 'C:/build/musescore-windows'
python ports/android/app/windows_ui/prepare_ndk_headers.py $ndk $headers
cmake -S ports/android -B $build -G Ninja `
  "-DCMAKE_C_COMPILER=$llvm/bin/clang.exe" "-DCMAKE_CXX_COMPILER=$llvm/bin/clang++.exe" `
  -DCMAKE_BUILD_TYPE=MinSizeRel "-DCMAKE_C_FLAGS=-I$deps/include" `
  "-DCMAKE_CXX_FLAGS=-I$deps/include -DNOMINMAX -D_WIN32_WINNT=0x0A00" `
  "-DCMAKE_EXE_LINKER_FLAGS=-L$deps/lib" "-DCMAKE_CXX_FLAGS_MINSIZEREL=-O1 -DNDEBUG" `
  "-DCMAKE_C_FLAGS_MINSIZEREL=-O1 -DNDEBUG" "-DCMAKE_PREFIX_PATH=$deps" `
  -DMUSE_BUILD_WINDOWS_UI=ON "-DMUSE_WINDOWS_DEPS=$deps" "-DMUSE_WINDOWS_SDL=$sdl" "-DMUSE_HOST_NDK_HEADERS=$headers"
cmake --build $build --target musescore_windows --parallel 8
```

The executable is at `$build/app/musescore_windows.exe`. Stage the application using the following layout:
- Rename the built executable to `MuseScore.exe` in the portable directory.
- Generate resources with `python ports/android/stage_assets.py <portable-directory>/assets`; copy corresponding project branding assets as in the Android build.
- Copy SDL2.dll, libEGL.dll, libGLESv2.dll, libopenal-1.dll, libc++.dll, libunwind.dll, libgcc_s_seh-1.dll, libstdc++-6.dll, libwinpthread-1.dll, libz-1.dll and zlib1.dll from the matching SDKs/runtime prefixes (the two zlib names were identical bytes in this preview). Check dependent DLL resolution before distribution. Include the applicable licenses. The portable data directory is created on first run and must never be included in a public package.
- Launch MuseScore.exe from the portable directory. Use the optional positional assets/data paths for isolated tests.

## Verification

The tested package starts on Windows with SDL2 / ANGLE (Intel UHD, D3D11) and opens a two-page example. The WinHTTP sound loader was tested on the same laptop against all 17 MS Basic pack files (56,689,852 bytes) on the project's public ms-basic-1 tag, using the built downloader and sound catalog. Every downloaded file passed SHA-256 verification. The source smoke harness is sound_download_smoke.cpp; link it with the objects compiled from windows_ui/sound_download.cpp and sound_packs.cpp using the same toolchain, -municode -lwinhttp -lbcrypt. Run the executable with a disposable cache path, followed optionally by pack indices. A zero exit status indicates all requested packs were installed.

Full Windows interactive parity, device compatibility and playback regression have not been completed. No cloud login or full MuseScore plugins compatibility is claimed. The Windows package is a preview; Android and Linux builds use their separate release assets.
