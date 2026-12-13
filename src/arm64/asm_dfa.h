// asm_dfa.h - the scanning DFA for ARM64 assembly, in the .dfa text format.
//
// Accepting state names double as token kinds, except for a few intermediate
// states that the lexer maps by hand (see asm_lexer.cc):
//
//   zero  → INT     the lone digit "0"
//   xonly → ID      "x" by itself is an identifier
//   xn    → REG     "x" + 1 digit
//   xnn   → REG     "x" + 2 digits
//   xz    → ID      "xz" is an identifier ...
//   xzr   → ZREG    ... but "xzr" is the zero register
//
// The DFA is deliberately careful around the letter x so that "x5" is a
// register, "x5a" is an identifier, and "xzr" beats the ID rule as the assembly
// language requires.
#pragma once

namespace arm64 {

inline constexpr const char* kAsmDfa = R"(.ALPHABET
0-9 a-z A-Z [ ] , : . -
.STATES
start
dot
DOTID!
ID!
LABEL!
zero!
zerox
HEXINT!
xonly!
xn!
xnn!
xz!
xzr!
COMMA!
LBRACK!
RBRACK!
neg
INT!
.TRANSITIONS
start   .               dot
dot     a-z A-Z 0-9     DOTID
DOTID   a-z A-Z 0-9     DOTID
start   a-w y-z A-Z     ID
ID      a-z A-Z 0-9     ID
ID      :               LABEL
start   0               zero
zero    x               zerox
zerox   a-f A-F 0-9     HEXINT
HEXINT  a-f A-F 0-9     HEXINT
start   x               xonly
xonly   a-y A-Z         ID
xonly   :               LABEL
xonly   0-9             xn
xn      0-9             xnn
xn      a-z A-Z         ID
xn      :               LABEL
xnn     a-z A-Z 0-9     ID
xnn     :               LABEL
xonly   z               xz
xz      r               xzr
xz      a-q s-z A-Z 0-9 ID
xz      :               LABEL
xzr     a-z A-Z 0-9     ID
xzr     :               LABEL
start   ,               COMMA
start   [               LBRACK
start   ]               RBRACK
start   -               neg
neg     1-9             INT
start   1-9             INT
INT     0-9             INT
)";

}  // namespace arm64
