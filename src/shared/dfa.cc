// dfa.cc - loading a DFA from its text format, and Simplified Maximal Munch.
//
// See dfa.h for the text format.
#include "shared/dfa.h"

#include <istream>
#include <sstream>

#include "shared/error.h"

namespace common {

namespace {

// Section headers in the .dfa text format.
const std::string kStates = ".STATES";
const std::string kTransitions = ".TRANSITIONS";
const std::string kInput = ".INPUT";

// Expands one alphabet item - either a single character "a" or a range "a-z" -
// into the characters it denotes.
std::string expandSymbol(const std::string& item) {
    if (item.size() == 1) return item;

    if (item.size() == 3 && item[1] == '-') {
        // Iterate as unsigned ints: a `char` counter would wrap past 0x7F and
        // never exceed the upper bound, looping forever on ranges like "~-\x7f".
        std::string chars;
        unsigned lo = static_cast<unsigned char>(item[0]);
        unsigned hi = static_cast<unsigned char>(item[2]);
        for (unsigned c = lo; c <= hi; ++c) chars += static_cast<char>(c);
        return chars;
    }

    throw CompileError("dfa", "malformed alphabet symbol '" + item + "'");
}

}  // namespace

// Looks the name up in the states seen so far; an unseen name becomes a new,
// non-accepting state with no transitions.
int Dfa::stateId(const std::string& name) {
    for (size_t i = 0; i < names_.size(); ++i) {
        if (names_[i] == name) return static_cast<int>(i);
    }

    names_.push_back(name);
    accepting_.push_back(false);
    transitions_.emplace_back();
    transitions_.back().fill(kNoState);
    return static_cast<int>(names_.size() - 1);
}

// Wraps the text in a stream and parses that.
Dfa Dfa::parse(std::string_view text) {
    std::istringstream in{std::string(text)};
    return parse(in);
}

// Reads the three sections in order: .ALPHABET, .STATES, .TRANSITIONS.
Dfa Dfa::parse(std::istream& in) {
    Dfa dfa;
    std::string word;

    // .ALPHABET - we don't need to store it: the transitions define the
    // characters that matter, and anything else simply has no transition.
    std::getline(in, word);
    while (in >> word && word != kStates) {
        expandSymbol(word);  // validates the syntax
    }

    // .STATES - whitespace-separated names; "name!" is accepting.
    while (in >> word && word != kTransitions) {
        bool accepting = word.size() > 1 && word.back() == '!';
        if (accepting) word.pop_back();

        int id = dfa.stateId(word);
        dfa.accepting_[id] = accepting;
        if (dfa.start_ == kNoState) dfa.start_ = id;
    }
    if (dfa.start_ == kNoState) throw CompileError("dfa", "no states declared");

    // .TRANSITIONS - one per line: "from sym sym... to".
    std::getline(in, word);  // rest of the header line
    std::string line;
    while (std::getline(in, line)) {
        if (line == kInput) break;

        std::istringstream fields(line);
        std::vector<std::string> items;
        while (fields >> word) items.push_back(word);
        if (items.empty()) continue;
        if (items.size() < 3) throw CompileError("dfa", "malformed transition '" + line + "'");

        int from = dfa.stateId(items.front());
        int to = dfa.stateId(items.back());
        for (size_t i = 1; i + 1 < items.size(); ++i) {
            for (unsigned char c : expandSymbol(items[i])) dfa.transitions_[from][c] = to;
        }
    }
    return dfa;
}

// Follows one transition per character; a missing transition rejects at once.
bool Dfa::accepts(std::string_view input) const {
    int state = start_;
    for (unsigned char c : input) {
        state = transitions_[state][c];
        if (state == kNoState) return false;
    }
    return accepting_[state];
}

// Runs the DFA as far as it can go from `pos`, then accepts or rejects the
// characters consumed. It never backs up to an earlier accepting state.
Dfa::Lexeme Dfa::munch(std::string_view input, size_t& pos) const {
    size_t begin = pos;
    int state = start_;

    while (pos < input.size()) {
        int next = transitions_[state][static_cast<unsigned char>(input[pos])];
        if (next == kNoState) break;
        state = next;
        ++pos;
    }

    if (!accepting_[state]) {
        std::string context(input.substr(begin, 20));
        throw CompileError("scanner", "cannot tokenize input at '" + context + "'");
    }
    return Lexeme{std::string(input.substr(begin, pos - begin)), names_[state]};
}

// Munches token after token until the input is used up.
std::vector<Dfa::Lexeme> Dfa::scan(std::string_view input) const {
    std::vector<Lexeme> lexemes;
    size_t pos = 0;
    while (pos < input.size()) lexemes.push_back(munch(input, pos));
    return lexemes;
}

}  // namespace common
