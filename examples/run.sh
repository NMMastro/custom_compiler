#!/bin/bash
# run.sh - compiles and runs every example, printing a short transcript.
# Invoked by `make examples`.
cd "$(dirname "$0")/.." || exit 1
BIN=bin
banner() { echo; echo "### $*"; }

banner "NCCL programs (ncclc --run)"
show() {  # show DESCRIPTION CMD...
    local desc="$1"; shift
    echo; echo "\$ $*    # $desc"
    "$@" 2> /tmp/nccl-dump.$$
    echo "→ returned $(grep -E '^x0:' /tmp/nccl-dump.$$ | awk '{print $2}')"
    rm -f /tmp/nccl-dump.$$
}
show "most frequent element, ties broken by |value| then sign" $BIN/ncclc --run examples/nccl/practice.nccl -a 4 4 4 2 2 2 -3 -3 -3
show "print 9172063 in base 29"                       $BIN/ncclc --run examples/nccl/radix.nccl 9172063 29
show "primes up to 50 (sieve on the heap)"           $BIN/ncclc --run examples/nccl/sieve.nccl 50
show "insertion sort of the input array"             $BIN/ncclc --run examples/nccl/sort.nccl -a 5 3 9 1 7
show "Collatz sequence of 6 (recursion)"             $BIN/ncclc --run examples/nccl/collatz.nccl 6
echo; echo "\$ echo 'hello, world' | $BIN/ncclc --run examples/nccl/reverse.nccl    # reverse stdin via a growing heap buffer"
echo 'hello, world' | $BIN/ncclc --run examples/nccl/reverse.nccl 2> /dev/null; echo

banner "Hand-written ARM64 assembly (asm | emu)"
echo; echo "\$ echo 'meowza!' | $BIN/emu <(asm examples/asm/tac.asm)    # reverse stdin"
$BIN/asm examples/asm/tac.asm > /tmp/tac.$$; echo 'meowza!' | $BIN/emu --quiet /tmp/tac.$$; echo; rm -f /tmp/tac.$$
echo; echo "\$ $BIN/emu <(asm examples/asm/stirling.asm) 6 3    # unsigned Stirling number f(6,3) in x0"
$BIN/asm examples/asm/stirling.asm > /tmp/st.$$; $BIN/emu /tmp/st.$$ 6 3 2>&1 | grep -E '^x0:' | awk '{print "→ x0 =", $2, "(225)"}'; rm -f /tmp/st.$$

banner "Relocating loader (examples/loader)"
echo; echo "\$ examples/loader/demo.sh    # loads an ARMCOM file at 0x10000, relocates it, runs it, prints it twice"
bash examples/loader/demo.sh
