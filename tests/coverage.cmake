# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Emit consistent coverage maps for inline helpers across ECU variants.
add_compile_options(
    -fprofile-instr-generate -fcoverage-mapping
    -femit-all-decls -ffunction-sections -mllvm -runtime-counter-relocation
)

# Keep each ECU's public functions and counters with their coverage maps.
# Still discard unused local helpers that reference optional callback tables.
add_link_options(
    -fprofile-instr-generate -fuse-ld=bfd
    -Wl,--gc-sections,--gc-keep-exported
)
