#!/usr/bin/sh
set -eu
cd "$(dirname "$0")"
slangc buffer.slang -profile spirv_1_3 -o buffer.spv -O3
