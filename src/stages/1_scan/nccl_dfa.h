// nccl_dfa.h - the scanning DFA for NCCL source, in the .dfa text format.
//
// Accepting states are named after the token kind they produce, with three
// exceptions handled in lexer.cc:
//
//   zero   → NUM      the single digit "0" (a NUM may not have leading zeros,
//                     so "0" cannot continue into more digits)
//   ID     → keyword  an ID whose text is a reserved word (wain, long, if, ...)
//                     is reported as that keyword's kind
//   exclam            "!" alone is not a token; only "!=" is
//
// Whitespace and comments are not in the DFA: the lexer skips them between
// tokens, as the NCCL specification treats them as separators rather than
// tokens.
#pragma once

namespace nccl {

inline constexpr const char* kNcclDfa = R"(.ALPHABET
a-z A-Z 0-9
[ ] { } ( )
= ! < > + - * / & % , ;
.STATES
start
LPAREN!
RPAREN!
LBRACE!
RBRACE!
PLUS!
MINUS!
STAR!
SLASH!
PCT!
COMMA!
SEMI!
LBRACK!
RBRACK!
AMP!
zero!
NUM!
BECOMES!
EQ!
exclam
NE!
LT!
GT!
LE!
GE!
ID!
.TRANSITIONS
start   (       LPAREN
start   )       RPAREN
start   {       LBRACE
start   }       RBRACE
start   +       PLUS
start   -       MINUS
start   *       STAR
start   /       SLASH
start   %       PCT
start   ,       COMMA
start   ;       SEMI
start   [       LBRACK
start   ]       RBRACK
start   &       AMP
start   0       zero
start   1-9     NUM
NUM     0-9     NUM
start   =       BECOMES
BECOMES =       EQ
start   !       exclam
exclam  =       NE
start   <       LT
start   >       GT
LT      =       LE
GT      =       GE
start   a-z A-Z     ID
ID      a-z A-Z 0-9 ID
)";

}  // namespace nccl
