// dfa.h - deterministic finite automata and Simplified Maximal Munch.
//
// Every scanner in this project is a DFA plus a munching loop. The DFA is
// described in a small text format so that it doubles as documentation:
//
//     .ALPHABET
//     a-z 0-9 ( )            characters or ranges, whitespace separated
//     .STATES
//     start ID! NUM!         a trailing '!' marks an accepting state;
//                            the first state listed is the start state
//     .TRANSITIONS
//     start a-z ID           from-state, one or more symbols, to-state
//     ID    a-z 0-9 ID
//     .INPUT                 optional; anything after it is left unread
//
// Simplified Maximal Munch (SMM) tokenizes a string by repeatedly running the
// DFA as far as it can go, then emitting the consumed text as one token if the
// DFA stopped in an accepting state, or failing otherwise. Unlike full maximal
// munch it never backtracks, which is what the NCCL specification requires.
#pragma once

#include <array>
#include <iosfwd>
#include <string>
#include <string_view>
#include <vector>

namespace common {

class Dfa {
public:
    // A token found by SMM: the text consumed and the accepting state it ended in.
    // The state name is how a scanner learns the token's kind.
    struct Lexeme {
        std::string text;
        std::string state;
    };

    // Parses the .ALPHABET/.STATES/.TRANSITIONS sections. Reading stops after
    // the ".INPUT" header line if one is present, leaving the rest of the stream
    // for the caller (for example, test strings to run through the DFA).
    static Dfa parse(std::istream& in);

    // Convenience overload for DFAs embedded in the program as string literals.
    static Dfa parse(std::string_view text);

    // Runs the DFA over the whole string: true iff it ends in an accepting state.
    bool accepts(std::string_view input) const;

    // Simplified Maximal Munch for one token, starting at input[pos]. Advances
    // pos past the consumed characters. Throws CompileError if the DFA stops in
    // a non-accepting state (including when it cannot consume a single char).
    Lexeme munch(std::string_view input, size_t& pos) const;

    // Simplified Maximal Munch for a whole string, with no whitespace skipping.
    std::vector<Lexeme> scan(std::string_view input) const;

private:
    // States are interned to small integers; -1 means "no transition".
    static constexpr int kNoState = -1;

    // The number for a state name, creating the state if it is new.
    int stateId(const std::string& name);

    std::vector<std::string> names_;
    std::vector<bool> accepting_;
    std::vector<std::array<int, 256>> transitions_;
    int start_ = kNoState;
};

}  // namespace common
