# Copyright 2026 AOSAR
# SPDX-License-Identifier: Apache-2.0

# Emit consistent coverage maps for inline helpers across ECU variants.
# Discard unused sections so they do not pull in optional callback tables.
add_compile_options(
    -fprofile-instr-generate -fcoverage-mapping
    -femit-all-decls -ffunction-sections -mllvm -runtime-counter-relocation
)
add_link_options(-fprofile-instr-generate -Wl,--gc-sections)
