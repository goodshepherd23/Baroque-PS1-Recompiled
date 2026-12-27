#!/usr/bin/env bash
# Installs glslc and the Vulkan headers under /usr/local for release builds on
# systems without ready-made packages: Ubuntu 20.04 (LunarG removed its Focal
# packages) and Intel Macs (Homebrew no longer builds bottles for them).
# Both come from the official sources, by commit; shaderc's DEPS file pins the
# libraries it uses. Needs git, python3, cmake, ninja and a C++17 compiler.
set -euo pipefail
work="$(mktemp -d)"
SUDO=''
if [[ "$(id -u)" != 0 ]]; then SUDO=sudo; fi

fetch() { # url commit folder
  git init -q "$3"
  git -C "$3" fetch -q --depth 1 "$1" "$2"
  git -C "$3" checkout -q FETCH_HEAD
  test "$(git -C "$3" rev-parse HEAD)" = "$2"
}

# shaderc v2024.1
fetch https://github.com/google/shaderc 47a9387ef5b3600d30d84c71ec77a59dc7db46fa "${work}/shaderc"
python3 "${work}/shaderc/utils/git-sync-deps"
cmake -S "${work}/shaderc" -B "${work}/shaderc/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSHADERC_SKIP_TESTS=ON -DSHADERC_SKIP_EXAMPLES=ON -DSHADERC_SKIP_COPYRIGHT_CHECK=ON
cmake --build "${work}/shaderc/build" --target glslc_exe

# Vulkan-Headers v1.3.283
fetch https://github.com/KhronosGroup/Vulkan-Headers eaa319dade959cb61ed2229c8ea42e307cc8f8b3 "${work}/headers"

${SUDO} mkdir -p /usr/local/bin /usr/local/include
${SUDO} install -m 755 "${work}/shaderc/build/glslc/glslc" /usr/local/bin/glslc
${SUDO} cp -R "${work}/headers/include/vulkan" "${work}/headers/include/vk_video" /usr/local/include/
/usr/local/bin/glslc --version
