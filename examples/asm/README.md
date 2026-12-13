# Hand-written ARM64 programs

Hand-written programs, runnable with
`bin/nccl asm prog.asm > prog.bin && bin/nccl emu prog.bin [args]`.

| File | What it does | Try |
|---|---|---|
| `tac.asm` | Reads stdin to end of file and writes it back reversed (memory-mapped I/O, the stack as a buffer). | `echo hi \| bin/nccl emu <(bin/nccl asm examples/asm/tac.asm)` |
| `stirling.asm` | Recursive procedure computing unsigned Stirling numbers of the first kind, f(n, k), preserving every register but x0. | `bin/nccl emu <(bin/nccl asm examples/asm/stirling.asm) 6 3` → x0 = 225 |
| `increasing.asm` + `compare.asm` | Reports (x0 = 1/0) whether the input array is strictly increasing according to an external `compare` procedure; `compare.asm` supplies an integer comparison. | `cat examples/asm/increasing.asm examples/asm/compare.asm \| bin/nccl asm > i.bin; bin/nccl emu -a i.bin 1 2 3` |
