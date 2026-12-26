#!/usr/bin/env python3
"""Prepare the host-only declaration subset of Android NDK r27c for Windows."""
import pathlib
import sys

ndk = pathlib.Path(sys.argv[1])
dest = pathlib.Path(sys.argv[2])
src = ndk / "toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include"
if not (src / "android/native_activity.h").is_file():
    raise SystemExit("Expected Android NDK r27c root")
dest.mkdir(parents=True, exist_ok=True)
(dest / "android").mkdir(exist_ok=True)
(dest / "jni.h").write_bytes((src / "jni.h").read_bytes())
for path in (src / "android").glob("*.h"):
    data = path.read_bytes().replace(b"#include <sys/cdefs.h>", b"")
    data = data.replace(b"AHARDWAREBUFFER_USAGE_FRONT_BUFFER = 1UL << 32", b"AHARDWAREBUFFER_USAGE_FRONT_BUFFER = 1ULL << 32")
    (dest / "android" / path.name).write_bytes(data)
(dest / "android/api-level.h").write_text(
    '#pragma once\n#ifdef __cplusplus\nextern "C" {\n#endif\n'
    'int android_get_device_api_level(void);\n#ifdef __cplusplus\n}\n#endif\n',
    encoding="utf-8")
