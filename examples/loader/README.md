# Relocating loader

`load.asm` is an ARM64 program that does what an operating system's loader
does: it takes an object file and a load address, places the code there,
fixes up every absolute address inside it, and runs it.

Input on stdin: an 8-byte load address α, then an ARMCOM file (see
[`docs/ARMCOM.md`](../../docs/ARMCOM.md)). Steps:

1. Read α and the ARMCOM header (cookie, endModule, endCode).
2. Copy the code segment to memory starting at α, printing each word with
   `printHex` as it goes.
3. Walk the footer. For every REL entry, the word it names holds a file
   offset; add α − 20 to turn it into the word's new absolute address.
4. Give the program a fresh stack (`sp = α + 0x10000`) and `blr` to α.
5. Print the code again from memory, so any self-modification shows.

`demo.sh` runs it on `relocate_me.asm`, whose `.8byte changeMe` is
relocated from `0x18` (its offset inside the file) to `0x10004`. The
program then stores 241 through that pointer, and the second listing shows
the word at `changeMe` changed.

The helpers `readWord`, `readHalfWord`, `readByte`, and `printHex` at the
bottom of `load.asm` are small I/O helpers written in the same style.
