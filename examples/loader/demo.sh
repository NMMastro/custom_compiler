#!/bin/bash
# demo.sh - the relocating loader, run on our toolchain.
#
# The loader (load.asm) reads a 64-bit load address α followed by an ARMCOM
# file from stdin, copies the code to α printing each word, applies the REL
# entries in the footer (adding α − 20 to every relocated word), jumps to α,
# and finally prints the code again - so self-modification is visible.
cd "$(dirname "$0")/../.." || exit 1
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT

bin/nccl asm examples/loader/load.asm > "$tmp/load.bin"           # the loader itself
bin/nccl asm --armcom examples/loader/relocate_me.asm > "$tmp/prog.com"   # the program to load
printf '.8byte 0x10000\n' | bin/nccl asm > "$tmp/alpha.bin"        # α = 0x10000

echo "--- relocate_me.asm (note '.8byte changeMe' at word 3: 0x18 before, 0x10004 after relocation)"
cat examples/loader/relocate_me.asm
echo "--- loader output"
cat "$tmp/alpha.bin" "$tmp/prog.com" | bin/nccl emu --quiet "$tmp/load.bin"
