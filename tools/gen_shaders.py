#!/usr/bin/env python3
"""Mengompilasi shader GLSL menjadi header C++ di native/generated.

Hasilnya ikut disimpan di repo, jadi build biasa tidak memerlukan skrip ini.
Jalankan ulang setelah mengubah berkas di native/shaders. Butuh glslangValidator di PATH.
"""
import pathlib
import struct
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent / "native"
SHADERS, OUT = ROOT / "shaders", ROOT / "generated"


def camel(name: str) -> str:
    return "".join(p.capitalize() for p in name.replace(".", "_").split("_"))


def compute(name: str) -> None:
    with tempfile.TemporaryDirectory() as tmp:
        spv = pathlib.Path(tmp) / "out.spv"
        run = subprocess.run(
            ["glslangValidator", "-V", "--target-env", "vulkan1.2", f"-I{SHADERS}", str(SHADERS / f"{name}.comp"), "-o", str(spv)],
            capture_output=True, text=True)
        if run.returncode:
            sys.exit(run.stdout + run.stderr)
        data = spv.read_bytes()
    words = struct.unpack(f"<{len(data) // 4}I", data)
    lines = [", ".join(f"0x{w:08x}" for w in words[i:i + 10]) for i in range(0, len(words), 10)]
    (OUT / f"spv_{name}.h").write_text(
        f"// Dibuat otomatis oleh tools/gen_shaders.py dari shaders/{name}.comp. Jangan diedit.\n"
        f"#pragma once\n#include <cstdint>\n\nstatic const uint32_t kSpv{camel(name)}[] = {{\n    "
        + ",\n    ".join(lines) + "};\n", encoding="utf-8", newline="\n")
    print(f"{name}: {len(data)} byte")


def opengl() -> None:
    parts = ["// Dibuat otomatis oleh tools/gen_shaders.py dari shaders/gl. Jangan diedit.\n#pragma once\n"]
    for f in sorted((SHADERS / "gl").iterdir()):
        parts.append(f'static const char* const kGl{camel(f.name)} = R"GLSL({f.read_text(encoding="utf-8")})GLSL";\n')
    (OUT / "gl_shaders.h").write_text("\n".join(parts), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    for shader in ("motion", "trace", "temporal", "atrous", "composite"):
        compute(shader)
    opengl()
