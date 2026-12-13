#!/bin/bash
# Assembler suite: byte-exact comparison with binaries produced by the
# reference assembler, an independent-encoder check of every
# instruction form, tokenizer output, and error handling.
cd "$(dirname "$0")" && source ../lib.sh

# --- golden: programs assembled by the reference assembler --------------------
for prog in tac print stirling; do
    "$NCCL" asm "$GOLDEN/asm/$prog.asm" > "$TMP/$prog.bin"
    check_bytes "reference assembler: $prog.asm" "$GOLDEN/asm/$prog.bin" "$TMP/$prog.bin"
done
# increasing.bin was built from `cat increasing.asm compare.asm`, as the original test did.
cat "$GOLDEN/asm/increasing.asm" "$GOLDEN/asm/compare.asm" | "$NCCL" asm > "$TMP/increasing.bin"
check_bytes "reference assembler: increasing.asm + compare.asm" "$GOLDEN/asm/increasing.bin" "$TMP/increasing.bin"

# --- golden: .8byte-only programs assembled by the reference assembler ---------
for prog in br30 add mult 2x-1 self-modifying; do
    "$NCCL" asm "$GOLDEN/asm/$prog.hex" > "$TMP/$prog.arm"
    check_bytes "reference assembler: $prog.hex" "$GOLDEN/asm/$prog.arm" "$TMP/$prog.arm"
done

# --- every instruction form vs. an independent Python encoder ----------------
"$NCCL" asm all_instrs.asm | xxd -p | tr -d '\n' > "$TMP/all.hex"; echo >> "$TMP/all.hex"
check_text "all instruction forms match independent encoder" all_instrs.hex "$TMP/all.hex"

# --- tokenizer -----------------------------------------------------------------
"$NCCL" asm --tokens tokens.asm > "$TMP/tokens.txt"
check_text "tokenizer output" tokens.expected "$TMP/tokens.txt"

# --- symbol table --------------------------------------------------------------
"$NCCL" asm --symbols all_instrs.asm 2> "$TMP/symbols.txt" > /dev/null
check_eq "symbol table" "$(printf 'loop 136\ndata 152\nend 208')" "$(cat "$TMP/symbols.txt")"

# --- errors ---------------------------------------------------------------------
for f in errors/*.asm; do
    check_error "error: $(basename "$f" .asm)" "$NCCL" asm "$f"
done

finish
