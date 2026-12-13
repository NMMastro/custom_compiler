// codegen.cc - stage 4: typed parse tree → ARM64 assembly text.
//
// See codegen.h for the register conventions, and docs/CODEGEN.md for the
// stack frame layout.
#include "stages/4_codegen/codegen.h"

#include <map>
#include <sstream>
#include <vector>

#include "shared/error.h"

namespace nccl {

namespace {

using common::CompileError;
using common::Node;

// Register conventions (see codegen.h).
const char* const kResult = "x0";      // expression results and return values
const char* const kScratch = "x1";     // left operand of binary operations
const char* const kCallTemp = "x5";    // procedure addresses during calls
const char* const kNull = "x6";        // NCCL's NULL
const char* const kEight = "x8";       // word size
const char* const kPrint = "x10";      // address of the print procedure
const char* const kStdin = "x11";
const char* const kStdout = "x12";
const char* const kFrame = "x29";
const char* const kLink = "x30";

// Accumulates assembly text with light formatting and generates unique labels.
class Emitter {
public:
    // Lines written as-is, with no indent (.import, ...).
    void directive(const std::string& text) { out_ << text << '\n'; }

    // "name:" on its own line.
    void label(const std::string& name) { out_ << name << ":\n"; }

    // An indented "//" comment line.
    void comment(const std::string& text) { out_ << "    // " << text << '\n'; }

    // An empty line between procedures.
    void blank() { out_ << '\n'; }

    // One indented instruction, with an optional comment after it.
    void instr(const std::string& text, const std::string& note = "") {
        out_ << "    " << text;
        if (!note.empty()) out_ << "    // " << note;
        out_ << '\n';
    }

    // The load-and-skip idiom: value may be a number or a label.
    void loadConstant(const std::string& reg, const std::string& value, const std::string& note = "") {
        instr("ldr " + reg + ", 8", note);
        instr("b 12");
        instr(".8byte " + value);
    }

    // Pushes a register onto the stack (the stack grows down by 8 bytes).
    void push(const std::string& reg) {
        instr("stur " + reg + ", [sp, -8]");
        instr("sub sp, sp, " + std::string(kEight));
    }

    // Pops the top of the stack into a register.
    void pop(const std::string& reg) {
        instr("add sp, sp, " + std::string(kEight));
        instr("ldur " + reg + ", [sp, -8]");
    }

    // A label no other call has returned, e.g. "else3".
    std::string newLabel(const std::string& prefix) { return prefix + std::to_string(counter_++); }

    // Everything emitted so far.
    std::string str() const { return out_.str(); }

private:
    std::ostringstream out_;
    int counter_ = 0;
};

// Where a variable lives: an offset from the frame pointer x29.
struct Variable {
    std::string type;
    int offset;
};

// The variables of the procedure being generated, by name.
using Frame = std::map<std::string, Variable>;

// A dcl node is "dcl type ID"; its type node is "type LONG" or "type LONG STAR".
std::string dclType(const Node& dcl) { return dcl.child(0).rhs.size() == 2 ? "long*" : "long"; }

// The variable name a dcl node declares.
const std::string& dclName(const Node& dcl) { return dcl.child(1).lexeme; }

// Generates one whole program. Each gen* method writes the code for one kind
// of node, recursing into its children.
class CodeGenerator {
public:
    // Imports, then wain, then every other procedure.
    std::string run(const Node& procedures) {
        emit_.directive(".import print");
        emit_.directive(".import init");
        emit_.directive(".import new");
        emit_.directive(".import delete");
        emit_.blank();

        // wain first (entry point is address 0), then the other procedures.
        const Node* node = &procedures;
        std::vector<const Node*> others;
        while (node->rule() == "procedures procedure procedures") {
            others.push_back(&node->child(0));
            node = &node->child(1);
        }

        genMain(node->child(0));
        for (const Node* procedure : others) genProcedure(*procedure);
        return emit_.str();
    }

private:
    // ---- procedures ------------------------------------------------------------

    // main → LONG WAIN LPAREN dcl COMMA dcl RPAREN LBRACE dcls statements RETURN expr SEMI RBRACE
    //
    // Frame:  [x29+16] saved x30   [x29+8] first parameter   [x29+0] second parameter
    //         [x29-8] first local ... (pushed by the declarations)
    void genMain(const Node& main) {
        const Node& first = main.child(3);
        const Node& second = main.child(5);
        Frame frame;
        int locals = 0;

        emit_.comment("==== wain ====");
        emit_.comment("constants used by every procedure");
        emit_.loadConstant(kEight, "8");
        emit_.loadConstant(kNull, "-65536", "NULL");
        emit_.loadConstant(kPrint, "print");
        emit_.loadConstant(kStdin, "0xc000000000010000", "stdin");
        emit_.loadConstant(kStdout, "0xc000000000010008", "stdout");

        emit_.comment("prologue: save return address, spill parameters, set frame pointer");
        emit_.push(kLink);
        emit_.push("x0");
        emit_.push("x1");
        frame[dclName(first)] = {dclType(first), 8};
        frame[dclName(second)] = {dclType(second), 0};
        emit_.instr("add x29, sp, xzr");

        emit_.comment("heap init: x1 = length of the input array, or 0");
        if (dclType(first) == "long") emit_.instr("sub x1, x1, x1");
        emit_.push(kLink);
        emit_.loadConstant(kCallTemp, "init");
        emit_.instr("blr " + std::string(kCallTemp));
        emit_.pop(kLink);

        genDcls(main.child(8), frame, locals);
        genStatements(main.child(9), frame);
        emit_.comment("return expression");
        genExpr(main.child(11), frame);

        emit_.comment("epilogue: restore return address, free the frame, return to the loader");
        emit_.instr("ldur x30, [x29, 16]");
        for (int i = 0; i < locals + 3; ++i) emit_.instr("add sp, sp, " + std::string(kEight));
        emit_.instr("br x30");
        emit_.blank();
    }

    // procedure → LONG ID LPAREN params RPAREN LBRACE dcls statements RETURN expr SEMI RBRACE
    //
    // The caller has already pushed its x29 and x30 and then the arguments in
    // order, so on entry the last argument is at [sp, 0]:
    //
    //   [x29 + 8*(n-1)] first parameter ... [x29 + 0] last parameter
    //   [x29 - 8] first local ...
    void genProcedure(const Node& procedure) {
        const std::string& name = procedure.child(1).lexeme;
        std::vector<const Node*> params = collectParams(procedure.child(3));
        Frame frame;
        int locals = 0;

        emit_.comment("==== procedure " + name + " ====");
        emit_.label("F" + name);
        emit_.instr("add x29, sp, xzr", "frame pointer = top of the argument block");
        for (size_t i = 0; i < params.size(); ++i) {
            int offset = static_cast<int>(params.size() - 1 - i) * 8;
            frame[dclName(*params[i])] = {dclType(*params[i]), offset};
        }

        genDcls(procedure.child(6), frame, locals);
        genStatements(procedure.child(7), frame);
        emit_.comment("return expression");
        genExpr(procedure.child(9), frame);

        for (int i = 0; i < locals; ++i) emit_.instr("add sp, sp, " + std::string(kEight));
        emit_.instr("br x30");
        emit_.blank();
    }

    // params → ε | paramlist;  paramlist → dcl | dcl COMMA paramlist
    static std::vector<const Node*> collectParams(const Node& params) {
        std::vector<const Node*> out;
        if (params.rhs.empty()) return out;

        const Node* list = &params.child(0);
        while (true) {
            out.push_back(&list->child(0));
            if (list->rhs.size() == 1) break;
            list = &list->child(2);
        }
        return out;
    }

    // ---- declarations ------------------------------------------------------------

    // dcls → ε | dcls dcl BECOMES (NUM | NULL) SEMI. Each local is pushed in
    // declaration order, so the k-th local is at [x29, -8k].
    void genDcls(const Node& dcls, Frame& frame, int& locals) {
        if (dcls.rhs.empty()) return;
        genDcls(dcls.child(0), frame, locals);

        const Node& dcl = dcls.child(1);
        const Node& init = dcls.child(3);
        ++locals;
        frame[dclName(dcl)] = {dclType(dcl), -8 * locals};

        emit_.comment("declaration: " + dclType(dcl) + " " + dclName(dcl) + " = " + init.lexeme);
        if (init.symbol == "NUM") {
            emit_.loadConstant(kResult, init.lexeme);
        } else {
            emit_.instr("add x0, x6, xzr");
        }
        emit_.push(kResult);
    }

    // ---- statements ------------------------------------------------------------------

    // statements → ε | statements statement
    void genStatements(const Node& statements, const Frame& frame) {
        if (statements.rhs.empty()) return;
        genStatements(statements.child(0), frame);
        genStatement(statements.child(1), frame);
    }

    // One branch per statement form in the grammar.
    void genStatement(const Node& statement, const Frame& frame) {
        const std::string rule = statement.rule();

        if (rule == "statement lvalue BECOMES expr SEMI") {
            emit_.comment("assignment");
            genLvalueAddress(statement.child(0), frame);
            emit_.push(kResult);
            genExpr(statement.child(2), frame);
            emit_.pop(kScratch);
            emit_.instr("stur x0, [x1, 0]");

        } else if (rule == "statement IF LPAREN test RPAREN LBRACE statements RBRACE ELSE LBRACE statements RBRACE") {
            std::string elseLabel = emit_.newLabel("else");
            std::string endLabel = emit_.newLabel("endif");
            emit_.comment("if");
            genTest(statement.child(2), frame, elseLabel);
            genStatements(statement.child(5), frame);
            emit_.instr("b " + endLabel);
            emit_.label(elseLabel);
            genStatements(statement.child(9), frame);
            emit_.label(endLabel);

        } else if (rule == "statement WHILE LPAREN test RPAREN LBRACE statements RBRACE") {
            std::string topLabel = emit_.newLabel("loop");
            std::string endLabel = emit_.newLabel("endloop");
            emit_.comment("while");
            emit_.label(topLabel);
            genTest(statement.child(2), frame, endLabel);
            genStatements(statement.child(5), frame);
            emit_.instr("b " + topLabel);
            emit_.label(endLabel);

        } else if (rule == "statement PRINTLN LPAREN expr RPAREN SEMI") {
            emit_.comment("println");
            genExpr(statement.child(2), frame);
            emit_.push(kLink);
            emit_.instr("blr " + std::string(kPrint));
            emit_.pop(kLink);

        } else if (rule == "statement PUTCHAR LPAREN expr RPAREN SEMI") {
            emit_.comment("putchar");
            genExpr(statement.child(2), frame);
            emit_.instr("stur x0, [x12, 0]");

        } else if (rule == "statement DELETE LBRACK RBRACK expr SEMI") {
            std::string skipLabel = emit_.newLabel("skipdelete");
            emit_.comment("delete [] (no-op for NULL)");
            genExpr(statement.child(3), frame);
            emit_.instr("cmp x0, x6");
            emit_.instr("b.eq " + skipLabel);
            emit_.push(kLink);
            emit_.loadConstant(kScratch, "delete");
            emit_.instr("blr x1");
            emit_.pop(kLink);
            emit_.label(skipLabel);

        } else {
            throw CompileError("code generator", "unknown statement form: " + rule);
        }
    }

    // test → expr OP expr. Branches to `falseLabel` when the test fails.
    // Pointers compare unsigned (hs/lo/hi/ls), integers signed (ge/lt/gt/le).
    void genTest(const Node& test, const Frame& frame, const std::string& falseLabel) {
        bool pointer = test.child(0).type == "long*";
        genExpr(test.child(0), frame);
        emit_.push(kResult);
        genExpr(test.child(2), frame);
        emit_.pop(kScratch);
        emit_.instr("cmp x1, x0");

        // Each condition is the opposite of the test, since we branch when it fails.
        const std::string& op = test.rhs[1];
        std::string cond;
        if (op == "EQ") cond = "ne";
        else if (op == "NE") cond = "eq";
        else if (op == "LT") cond = pointer ? "hs" : "ge";
        else if (op == "LE") cond = pointer ? "hi" : "gt";
        else if (op == "GE") cond = pointer ? "lo" : "lt";
        else if (op == "GT") cond = pointer ? "ls" : "le";
        emit_.instr("b." + cond + " " + falseLabel, "branch if the test is false");
    }

    // ---- expressions -------------------------------------------------------------------

    // Leaves the address of an lvalue in x0.
    void genLvalueAddress(const Node& lvalue, const Frame& frame) {
        const std::string rule = lvalue.rule();

        if (rule == "lvalue ID") {
            int offset = frame.at(lvalue.child(0).lexeme).offset;
            emit_.loadConstant(kScratch, std::to_string(offset), "&" + lvalue.child(0).lexeme);
            emit_.instr("add x0, x29, x1");
        } else if (rule == "lvalue LPAREN lvalue RPAREN") {
            genLvalueAddress(lvalue.child(1), frame);
        } else {  // lvalue STAR factor: the pointer's value is the address
            genFactor(lvalue.child(1), frame);
        }
    }

    // expr → term | expr PLUS term | expr MINUS term
    void genExpr(const Node& expr, const Frame& frame) {
        if (expr.rule() == "expr term") {
            genTerm(expr.child(0), frame);
            return;
        }

        const std::string& lhsType = expr.child(0).type;
        const std::string& rhsType = expr.child(2).type;
        genExpr(expr.child(0), frame);
        emit_.push(kResult);
        genTerm(expr.child(2), frame);
        emit_.pop(kScratch);

        if (expr.rhs[1] == "PLUS") {
            // Pointer arithmetic scales the integer operand by the word size.
            if (lhsType == "long*" && rhsType == "long") emit_.instr("mul x0, x0, x8", "scale index");
            if (lhsType == "long" && rhsType == "long*") emit_.instr("mul x1, x1, x8", "scale index");
            emit_.instr("add x0, x1, x0");
        } else {
            if (lhsType == "long*" && rhsType == "long") emit_.instr("mul x0, x0, x8", "scale index");
            emit_.instr("sub x0, x1, x0");
            if (lhsType == "long*" && rhsType == "long*") emit_.instr("sdiv x0, x0, x8", "pointer difference in words");
        }
    }

    // term → factor | term STAR factor | term SLASH factor | term PCT factor
    void genTerm(const Node& term, const Frame& frame) {
        if (term.rule() == "term factor") {
            genFactor(term.child(0), frame);
            return;
        }

        genTerm(term.child(0), frame);
        emit_.push(kResult);
        genFactor(term.child(2), frame);
        emit_.pop(kScratch);

        const std::string& op = term.rhs[1];
        if (op == "STAR") {
            emit_.instr("mul x0, x1, x0");
        } else if (op == "SLASH") {
            emit_.instr("sdiv x0, x1, x0");
        } else {  // PCT: x1 - (x1 / x0) * x0
            emit_.instr("sdiv x2, x1, x0");
            emit_.instr("mul x2, x2, x0");
            emit_.instr("sub x0, x1, x2");
        }
    }

    // One branch per factor form in the grammar; each leaves its value in x0.
    void genFactor(const Node& factor, const Frame& frame) {
        const std::string rule = factor.rule();

        if (rule == "factor NUM") {
            emit_.loadConstant(kResult, factor.child(0).lexeme);

        } else if (rule == "factor NULL") {
            emit_.instr("add x0, x6, xzr", "NULL");

        } else if (rule == "factor ID") {
            const std::string& name = factor.child(0).lexeme;
            emit_.instr("ldur x0, [x29, " + std::to_string(frame.at(name).offset) + "]", name);

        } else if (rule == "factor LPAREN expr RPAREN") {
            genExpr(factor.child(1), frame);

        } else if (rule == "factor STAR factor") {
            genFactor(factor.child(1), frame);
            emit_.instr("ldur x0, [x0, 0]", "dereference");

        } else if (rule == "factor AMP lvalue") {
            genLvalueAddress(factor.child(1), frame);

        } else if (rule == "factor GETCHAR LPAREN RPAREN") {
            emit_.instr("ldur x0, [x11, 0]", "getchar");

        } else if (rule == "factor NEW LONG LBRACK expr RBRACK") {
            std::string okLabel = emit_.newLabel("newok");
            emit_.comment("new long[...]: the library returns 0 on failure, NCCL wants NULL");
            genExpr(factor.child(3), frame);
            emit_.push(kLink);
            emit_.loadConstant(kScratch, "new");
            emit_.instr("blr x1");
            emit_.pop(kLink);
            emit_.instr("cmp x0, xzr");
            emit_.instr("b.ne " + okLabel);
            emit_.instr("add x0, x6, xzr");
            emit_.label(okLabel);

        } else if (rule == "factor ID LPAREN RPAREN") {
            genCall(factor.child(0).lexeme, nullptr, frame);

        } else if (rule == "factor ID LPAREN arglist RPAREN") {
            genCall(factor.child(0).lexeme, &factor.child(2), frame);

        } else {
            throw CompileError("code generator", "unknown factor form: " + rule);
        }
    }

    // Calling convention: the caller saves its own x29 and x30, pushes the
    // arguments left to right, calls, then pops everything back.
    void genCall(const std::string& name, const Node* arglist, const Frame& frame) {
        emit_.comment("call " + name);
        emit_.push(kFrame);
        emit_.push(kLink);

        int argCount = 0;
        for (const Node* list = arglist; list != nullptr; list = list->rhs.size() == 3 ? &list->child(2) : nullptr) {
            genExpr(list->child(0), frame);
            emit_.push(kResult);
            ++argCount;
        }

        emit_.loadConstant(kCallTemp, "F" + name);
        emit_.instr("blr " + std::string(kCallTemp));

        for (int i = 0; i < argCount; ++i) emit_.instr("add sp, sp, " + std::string(kEight));
        emit_.pop(kLink);
        emit_.pop(kFrame);
    }

    Emitter emit_;
};

}  // namespace

// Stage 4 entry point.
std::string generate(const Node& root) {
    if (root.symbol != "procedures") throw CompileError("code generator", "expected a 'procedures' tree");
    return CodeGenerator().run(root);
}

}  // namespace nccl
