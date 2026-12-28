#!/bin/sh
# Builds build/viceunbound.elf. PS5_PAYLOAD_SDK is where the PS5 payload SDK is; the README says which one is needed.
set -e
cd "$(dirname "$0")"
sdk=${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}
xs=third_party/xs-gta6-ps5
mkdir -p build
"$sdk/bin/prospero-clang++" -std=c++20 -fno-exceptions -fno-rtti -Wall -Wextra -Wno-missing-field-initializers -O2 \
    -ffunction-sections -Wl,--gc-sections,--strip-debug \
    -Isrc/include -I$xs/loader/include -I$xs/include -o build/viceunbound.elf src/main.cpp \
    $xs/loader/src/process.cpp $xs/loader/src/physical.cpp $xs/loader/src/page_tables.cpp $xs/loader/src/remote.cpp \
    $xs/loader/src/shared_memory.cpp $xs/loader/src/files.cpp $xs/core/src/text.cpp
ls -l build/viceunbound.elf
