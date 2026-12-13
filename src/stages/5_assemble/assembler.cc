// assembler.cc - stage 5: ARM64 assembly text → an object file, in two passes.
//
// See assembler.h for the source syntax and how labels are resolved.
#include "stages/5_assemble/assembler.h"

#include <map>
#include <set>

#include "shared/error.h"
#include "shared/isa.h"
#include "stages/5_assemble/asm_lexer.h"

namespace arm64 {

namespace {

using common::CompileError;
using common::Token;

// Every error names the source line it came from.
[[noreturn]] void fail(size_t line, const std::string& message) {
    throw CompileError("assembler", "line " + std::to_string(line) + ": " + message);
}

// One source line's tokens, with the labels already split off.
struct Line {
    size_t number = 0;                // 1-based source line, for error messages
    std::vector<std::string> labels;  // label names defined here (colon removed)
    std::vector<Token> body;          // the instruction or directive, if any
    uint64_t address = 0;             // assigned in pass 1
};

// Splits the token stream at NEWLINEs and separates leading labels.
std::vector<Line> groupLines(const std::vector<Token>& tokens) {
    std::vector<Line> lines;
    Line current;
    current.number = 1;

    // Ends the current line (keeping it only if it has something on it).
    auto flush = [&]() {
        if (!current.labels.empty() || !current.body.empty()) lines.push_back(current);
        size_t next = current.number + 1;
        current = Line{};
        current.number = next;
    };

    for (const Token& token : tokens) {
        if (token.kind == "NEWLINE") {
            flush();
        } else if (token.kind == "LABEL" && current.body.empty()) {
            current.labels.push_back(token.lexeme.substr(0, token.lexeme.size() - 1));
        } else if (token.kind == "LABEL") {
            fail(current.number, "label '" + token.lexeme + "' must come before the instruction");
        } else {
            current.body.push_back(token);
        }
    }
    flush();
    return lines;
}

// A cursor over one line's body tokens, with the checks operand parsing needs.
class Operands {
public:
    // Starts at the line's first body token (the mnemonic).
    Operands(const Line& line) : line_(line), tokens_(line.body) {}

    // True once every token on the line has been taken.
    bool atEnd() const { return pos_ >= tokens_.size(); }

    // The next token, without consuming it. Fails at the end of the line.
    const Token& peek() const {
        if (atEnd()) fail(line_.number, "unexpected end of line in '" + mnemonic() + "'");
        return tokens_[pos_];
    }

    // The next token, consumed.
    const Token& take() { const Token& t = peek(); ++pos_; return t; }

    // Consumes a token of the given kind, or fails naming `what` was expected.
    void expect(const std::string& kind, const char* what) {
        if (atEnd() || tokens_[pos_].kind != kind) {
            fail(line_.number, "expected " + std::string(what) + " in '" + mnemonic() + "'");
        }
        ++pos_;
    }

    // Fails if anything is left on the line.
    void expectEnd() {
        if (!atEnd()) fail(line_.number, "unexpected '" + peek().lexeme + "' after '" + mnemonic() + "'");
    }

    // A register in a d or n slot: x0..x30, or sp (encoded as 31). xzr is rejected.
    uint32_t regOrSp() {
        const Token& t = take();
        if (t.kind == "REG") return regNumber(t);
        if (t.kind == "ID" && t.lexeme == "sp") return kRegSpecial;
        if (t.kind == "ZREG") fail(line_.number, "xzr is not allowed as a destination or first source");
        fail(line_.number, "expected register, found '" + t.lexeme + "'");
    }

    // A register in the m slot: x0..x30, or xzr (encoded as 31). sp is rejected.
    uint32_t regOrZero() {
        const Token& t = take();
        if (t.kind == "REG") return regNumber(t);
        if (t.kind == "ZREG") return kRegSpecial;
        if (t.kind == "ID" && t.lexeme == "sp") fail(line_.number, "sp is not allowed as the second source");
        fail(line_.number, "expected register, found '" + t.lexeme + "'");
    }

    // An INT or HEXINT literal as a signed 64-bit value.
    int64_t integer() {
        const Token& t = take();
        return literalValue(t);
    }

    // The value of an INT or HEXINT token. Hex literals may use all 64 bits,
    // so 0xFFFFFFFFFFFFFFFF is -1.
    int64_t literalValue(const Token& t) const {
        try {
            if (t.kind == "INT") return std::stoll(t.lexeme);
            if (t.kind == "HEXINT") return static_cast<int64_t>(std::stoull(t.lexeme.substr(2), nullptr, 16));
        } catch (const std::out_of_range&) {
            fail(line_.number, "integer literal '" + t.lexeme + "' does not fit in 64 bits");
        }
        fail(line_.number, "expected integer, found '" + t.lexeme + "'");
    }

private:
    // The line's first token, for error messages.
    std::string mnemonic() const { return tokens_.empty() ? "" : tokens_[0].lexeme; }

    // "x17" → 17. Fails for x31 and above.
    uint32_t regNumber(const Token& t) const {
        int n = std::stoi(t.lexeme.substr(1));
        if (n > 30) fail(line_.number, "register '" + t.lexeme + "' does not exist (x0..x30)");
        return static_cast<uint32_t>(n);
    }

    const Line& line_;
    const std::vector<Token>& tokens_;
    size_t pos_ = 0;
};

// Holds the state shared by the two passes: the lines, the label addresses,
// and the object file being built.
class Assembler {
public:
    // Groups the tokens into lines up front; both passes walk these.
    explicit Assembler(const std::vector<Token>& tokens) : lines_(groupLines(tokens)) {}

    // Runs both passes and hands back the finished object file.
    ObjectFile run(SymbolTable* symbols) {
        assignAddresses();
        for (const Line& line : lines_) emitLine(line);

        if (symbols) *symbols = symbolTable_;
        return std::move(object_);
    }

private:
    // Pass 1: record labels, imports and exports; compute every line's address.
    void assignAddresses() {
        uint64_t address = 0;

        for (Line& line : lines_) {
            line.address = address;
            for (const std::string& label : line.labels) {
                if (labels_.count(label)) fail(line.number, "duplicate label '" + label + "'");
                labels_[label] = address;
                symbolTable_.emplace_back(label, address);
            }
            if (line.body.empty()) continue;

            const Token& head = line.body[0];
            if (head.kind == "DOTID") {
                if (head.lexeme == ".8byte") {
                    address += 8;
                } else if (head.lexeme == ".import" || head.lexeme == ".export") {
                    if (line.body.size() != 2 || line.body[1].kind != "ID") {
                        fail(line.number, head.lexeme + " takes exactly one symbol name");
                    }
                    (head.lexeme == ".import" ? imports_ : exports_).insert(line.body[1].lexeme);
                } else {
                    fail(line.number, "unknown directive '" + head.lexeme + "'");
                }
            } else if (head.kind == "ID") {
                if (findInstr(head.lexeme) == nullptr) fail(line.number, "unknown instruction '" + head.lexeme + "'");
                address += 4;
            } else {
                fail(line.number, "expected an instruction or directive, found '" + head.lexeme + "'");
            }
        }

        // Every label is known now, so exports and imports can be checked.
        for (const std::string& name : exports_) {
            if (!labels_.count(name)) throw CompileError("assembler", ".export of undefined label '" + name + "'");
            object_.exports.push_back({name, labels_.at(name)});
        }
        for (const std::string& name : imports_) {
            if (labels_.count(name)) throw CompileError("assembler", "'" + name + "' is both imported and defined");
        }
    }

    // Pass 2: encode one line.
    void emitLine(const Line& line) {
        if (line.body.empty()) return;

        const Token& head = line.body[0];
        if (head.kind == "DOTID") {
            if (head.lexeme == ".8byte") emitWord(line);
            return;  // .import / .export produce no code
        }
        emitInstruction(line);
    }

    // .8byte: a literal, a local label (recorded for relocation), or an
    // imported name (written as 0 and recorded for the linker).
    void emitWord(const Line& line) {
        if (line.body.size() != 2) fail(line.number, ".8byte takes exactly one value");

        const Token& value = line.body[1];
        uint64_t word = 0;
        if (value.kind == "ID") {
            auto label = labels_.find(value.lexeme);
            if (label != labels_.end()) {
                word = label->second;
                object_.relocations.push_back(object_.code.size());
            } else if (imports_.count(value.lexeme)) {
                object_.imports.push_back({value.lexeme, object_.code.size()});
            } else {
                fail(line.number, "undefined label '" + value.lexeme + "'");
            }
        } else {
            word = static_cast<uint64_t>(Operands(line).literalValue(value));
        }
        appendLittleEndian(word, 8);
    }

    // Reads the operands the instruction's form calls for, then encodes it.
    void emitInstruction(const Line& line) {
        Operands ops(line);
        const Token& head = ops.take();
        Instr instr;
        instr.spec = findInstr(head.lexeme);

        // "b" followed by ".eq" etc. is a conditional branch.
        if (head.lexeme == "b" && !ops.atEnd() && ops.peek().kind == "DOTID") {
            std::string suffix = ops.take().lexeme.substr(1);
            auto cond = findCondition(suffix);
            if (!cond) fail(line.number, "unknown condition code '." + suffix + "'");
            instr.spec = findInstr("b.cond");
            instr.cond = *cond;
        }

        switch (instr.spec->form) {
            case Form::Rrr:
                instr.d = ops.regOrSp();  ops.expect("COMMA", "','");
                instr.n = ops.regOrSp();  ops.expect("COMMA", "','");
                instr.m = ops.regOrZero();
                break;

            case Form::Cmp:
                instr.n = ops.regOrSp();  ops.expect("COMMA", "','");
                instr.m = ops.regOrZero();
                break;

            case Form::RBranch:
                instr.n = ops.regOrSp();
                break;

            case Form::Mem:
                instr.d = ops.regOrSp();  ops.expect("COMMA", "','");
                ops.expect("LBRACK", "'['");
                instr.n = ops.regOrSp();  ops.expect("COMMA", "','");
                instr.imm = ops.integer();
                ops.expect("RBRACK", "']'");
                break;

            case Form::PcLoad:
                instr.d = ops.regOrSp();  ops.expect("COMMA", "','");
                instr.imm = pcRelative(line, ops);
                break;

            case Form::Branch:
            case Form::CondBranch:
                instr.imm = pcRelative(line, ops);
                break;
        }
        ops.expectEnd();

        // encode() doesn't know line numbers, so add the line to its errors.
        try {
            appendLittleEndian(encode(instr), 4);
        } catch (const CompileError& e) {
            fail(line.number, e.message());
        }
    }

    // A branch/ldr target: an integer is used as-is (a byte offset); a label
    // becomes the offset from this instruction to the label.
    int64_t pcRelative(const Line& line, Operands& ops) {
        const Token& t = ops.peek();
        if (t.kind == "ID") {
            ops.take();
            auto label = labels_.find(t.lexeme);
            if (label == labels_.end()) fail(line.number, "undefined label '" + t.lexeme + "'");
            return static_cast<int64_t>(label->second) - static_cast<int64_t>(line.address);
        }
        return ops.integer();
    }

    // Appends the low `bytes` bytes of `value`, least significant first.
    void appendLittleEndian(uint64_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) object_.code.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }

    std::vector<Line> lines_;
    std::map<std::string, uint64_t> labels_;
    SymbolTable symbolTable_;
    std::set<std::string> imports_;
    std::set<std::string> exports_;
    ObjectFile object_;
};

}  // namespace

// Assembles already-scanned tokens.
ObjectFile assemble(const std::vector<Token>& tokens, SymbolTable* symbols) {
    return Assembler(tokens).run(symbols);
}

// Stage 5 entry point: scans the text, then assembles the tokens.
ObjectFile assemble(std::string_view source, SymbolTable* symbols) {
    return assemble(tokenizeAssembly(source), symbols);
}

}  // namespace arm64
