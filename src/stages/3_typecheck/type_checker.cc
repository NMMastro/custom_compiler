// type_checker.cc - stage 3: checks a parse tree's names and types, and
// records each expression's type on its node.
//
// See type_checker.h for the rules being enforced.
#include "stages/3_typecheck/type_checker.h"

#include <map>
#include <string>
#include <vector>

#include "shared/error.h"

namespace nccl {

namespace {

using common::CompileError;
using common::Node;

// The only two types in NCCL.
const std::string kLong = "long";
const std::string kPtr = "long*";

// Every check that fails ends here.
[[noreturn]] void fail(const std::string& message) {
    throw CompileError("type checker", message);
}

// The variables of one procedure: name → type.
struct Scope {
    std::string procedure;
    std::map<std::string, std::string> variables;

    // The type of a declared variable; fails if it was never declared.
    const std::string& lookup(const std::string& name) const {
        auto it = variables.find(name);
        if (it == variables.end()) fail("variable '" + name + "' used before declaration in " + procedure);
        return it->second;
    }
};

// A dcl node is "dcl type ID"; its type node is "type LONG" or "type LONG STAR".
std::string dclType(const Node& dcl) {
    return dcl.child(0).rhs.size() == 2 ? kPtr : kLong;
}

// The variable name a dcl node declares.
const std::string& dclName(const Node& dcl) { return dcl.child(1).lexeme; }

// Walks the tree once, top to bottom. The only state kept between procedures
// is the signature of each procedure seen so far.
class TypeChecker {
public:
    // procedures → procedure procedures | main
    void checkProcedures(Node& node) {
        if (node.rule() == "procedures main") {
            checkMain(node.child(0));
        } else {  // procedures procedure procedures
            checkProcedure(node.child(0));
            checkProcedures(node.child(1));
        }
    }

private:
    // ---- declarations --------------------------------------------------------

    // Adds one variable to the scope, and types its ID leaf.
    void declare(Node& dcl, Scope& scope) {
        const std::string& name = dclName(dcl);
        if (scope.variables.count(name)) fail("variable '" + name + "' declared twice in " + scope.procedure);

        scope.variables[name] = dclType(dcl);
        dcl.child(1).type = dclType(dcl);
    }

    // params → ε | paramlist;  paramlist → dcl | dcl COMMA paramlist
    void declareParams(Node& params, Scope& scope, std::vector<std::string>& signature) {
        if (params.rhs.empty()) return;

        Node* list = &params.child(0);
        while (true) {
            declare(list->child(0), scope);
            signature.push_back(dclType(list->child(0)));
            if (list->rhs.size() == 1) break;
            list = &list->child(2);
        }
    }

    // dcls → ε | dcls dcl BECOMES NUM SEMI | dcls dcl BECOMES NULL SEMI
    void checkDcls(Node& dcls, Scope& scope) {
        if (dcls.rhs.empty()) return;
        checkDcls(dcls.child(0), scope);

        Node& dcl = dcls.child(1);
        std::string initType = typeOf(dcls.child(3), scope);
        if (dclType(dcl) != initType) {
            fail("variable '" + dclName(dcl) + "' of type " + dclType(dcl) + " initialized with " + initType);
        }
        declare(dcl, scope);
    }

    // ---- procedures ------------------------------------------------------------

    // main → LONG WAIN LPAREN dcl COMMA dcl RPAREN LBRACE dcls statements RETURN expr SEMI RBRACE
    void checkMain(Node& main) {
        Scope scope{"wain", {}};

        Node& first = main.child(3);
        Node& second = main.child(5);
        declare(first, scope);
        declare(second, scope);
        if (dclType(second) != kLong) fail("the second parameter of wain must be long");

        checkDcls(main.child(8), scope);
        checkStatements(main.child(9), scope);
        if (typeOf(main.child(11), scope) != kLong) fail("wain must return long");
    }

    // procedure → LONG ID LPAREN params RPAREN LBRACE dcls statements RETURN expr SEMI RBRACE
    void checkProcedure(Node& procedure) {
        const std::string& name = procedure.child(1).lexeme;
        if (procedures_.count(name)) fail("procedure '" + name + "' declared twice");

        Scope scope{name, {}};
        std::vector<std::string> signature;
        declareParams(procedure.child(3), scope, signature);
        procedures_[name] = signature;  // declared from its header on, so recursion works

        checkDcls(procedure.child(6), scope);
        checkStatements(procedure.child(7), scope);
        if (typeOf(procedure.child(9), scope) != kLong) fail("procedure '" + name + "' must return long");
    }

    // ---- statements ------------------------------------------------------------

    // statements → ε | statements statement
    void checkStatements(Node& statements, Scope& scope) {
        if (statements.rhs.empty()) return;
        checkStatements(statements.child(0), scope);
        checkStatement(statements.child(1), scope);
    }

    // One branch per statement form in the grammar.
    void checkStatement(Node& statement, Scope& scope) {
        const std::string rule = statement.rule();

        if (rule == "statement lvalue BECOMES expr SEMI") {
            std::string lhs = typeOf(statement.child(0), scope);
            std::string rhs = typeOf(statement.child(2), scope);
            if (lhs != rhs) fail("cannot assign " + rhs + " to " + lhs);

        } else if (rule == "statement IF LPAREN test RPAREN LBRACE statements RBRACE ELSE LBRACE statements RBRACE") {
            checkTest(statement.child(2), scope);
            checkStatements(statement.child(5), scope);
            checkStatements(statement.child(9), scope);

        } else if (rule == "statement WHILE LPAREN test RPAREN LBRACE statements RBRACE") {
            checkTest(statement.child(2), scope);
            checkStatements(statement.child(5), scope);

        } else if (rule == "statement PRINTLN LPAREN expr RPAREN SEMI") {
            if (typeOf(statement.child(2), scope) != kLong) fail("println requires a long");

        } else if (rule == "statement PUTCHAR LPAREN expr RPAREN SEMI") {
            if (typeOf(statement.child(2), scope) != kLong) fail("putchar requires a long");

        } else if (rule == "statement DELETE LBRACK RBRACK expr SEMI") {
            if (typeOf(statement.child(3), scope) != kPtr) fail("delete [] requires a long*");

        } else {
            fail("unknown statement form: " + rule);
        }
    }

    // test → expr (EQ|NE|LT|LE|GE|GT) expr: both sides the same type.
    void checkTest(Node& test, Scope& scope) {
        std::string lhs = typeOf(test.child(0), scope);
        std::string rhs = typeOf(test.child(2), scope);
        if (lhs != rhs) fail("cannot compare " + lhs + " with " + rhs);
    }

    // ---- expressions -----------------------------------------------------------

    // Computes, records and returns the type of an expression subtree.
    std::string typeOf(Node& node, Scope& scope) {
        node.type = computeType(node, scope);
        return node.type;
    }

    // The typing rule for each expression form. Children are typed first
    // (through typeOf), so the whole subtree ends up annotated.
    std::string computeType(Node& node, Scope& scope) {
        const std::string rule = node.rule();
        const std::string& sym = node.symbol;

        // Leaves.
        if (sym == "NUM") return kLong;
        if (sym == "NULL") return kPtr;

        // Pass-throughs.
        if (rule == "expr term" || rule == "term factor" || rule == "factor NUM" || rule == "factor NULL") {
            return typeOf(node.child(0), scope);
        }
        if (rule == "factor LPAREN expr RPAREN" || rule == "lvalue LPAREN lvalue RPAREN") {
            return typeOf(node.child(1), scope);
        }

        // Variables.
        if (rule == "factor ID" || rule == "lvalue ID") {
            Node& id = node.child(0);
            id.type = scope.lookup(id.lexeme);
            return id.type;
        }

        // Pointer operators.
        if (rule == "factor STAR factor" || rule == "lvalue STAR factor") {
            if (typeOf(node.child(1), scope) != kPtr) fail("cannot dereference a long");
            return kLong;
        }
        if (rule == "factor AMP lvalue") {
            if (typeOf(node.child(1), scope) != kLong) fail("cannot take the address of a long*");
            return kPtr;
        }
        if (rule == "factor NEW LONG LBRACK expr RBRACK") {
            if (typeOf(node.child(3), scope) != kLong) fail("new long[...] requires a long size");
            return kPtr;
        }

        // Arithmetic.
        if (rule == "term term STAR factor" || rule == "term term SLASH factor" || rule == "term term PCT factor") {
            std::string lhs = typeOf(node.child(0), scope);
            std::string rhs = typeOf(node.child(2), scope);
            if (lhs != kLong || rhs != kLong) fail("'" + node.rhs[1] + "' requires two longs");
            return kLong;
        }
        if (rule == "expr expr PLUS term") {
            std::string lhs = typeOf(node.child(0), scope);
            std::string rhs = typeOf(node.child(2), scope);
            if (lhs == kLong && rhs == kLong) return kLong;
            if (lhs != rhs) return kPtr;  // ptr + int or int + ptr
            fail("cannot add two pointers");
        }
        if (rule == "expr expr MINUS term") {
            std::string lhs = typeOf(node.child(0), scope);
            std::string rhs = typeOf(node.child(2), scope);
            if (lhs == kLong && rhs == kLong) return kLong;
            if (lhs == kPtr && rhs == kLong) return kPtr;
            if (lhs == kPtr && rhs == kPtr) return kLong;
            fail("cannot subtract a long* from a long");
        }

        // Calls.
        if (rule == "factor GETCHAR LPAREN RPAREN") return kLong;
        if (rule == "factor ID LPAREN RPAREN" || rule == "factor ID LPAREN arglist RPAREN") {
            const std::string& name = node.child(0).lexeme;
            if (scope.variables.count(name)) fail("'" + name + "' is a variable in " + scope.procedure + ", not a procedure");

            auto callee = procedures_.find(name);
            if (callee == procedures_.end()) fail("procedure '" + name + "' called before its declaration");

            std::vector<std::string> args;
            if (node.rhs.size() == 4) collectArgs(node.child(2), scope, args);
            if (args != callee->second) {
                fail("call to '" + name + "' has " + std::to_string(args.size()) + " argument(s) of types " +
                     join(args) + ", expected " + join(callee->second));
            }
            return kLong;
        }

        fail("unknown expression form: " + rule);
    }

    // arglist → expr | expr COMMA arglist
    void collectArgs(Node& arglist, Scope& scope, std::vector<std::string>& types) {
        types.push_back(typeOf(arglist.child(0), scope));
        if (arglist.rhs.size() == 3) collectArgs(arglist.child(2), scope, types);
    }

    // Formats a list of types for an error message, e.g. "(long, long*)".
    static std::string join(const std::vector<std::string>& types) {
        std::string s = "(";
        for (size_t i = 0; i < types.size(); ++i) s += (i ? ", " : "") + types[i];
        return s + ")";
    }

    std::map<std::string, std::vector<std::string>> procedures_;  // name → signature
};

}  // namespace

// Stage 3 entry point.
void typeCheck(Node& root) {
    if (root.symbol != "procedures") fail("expected a 'procedures' tree, found '" + root.symbol + "'");
    TypeChecker().checkProcedures(root);
}

}  // namespace nccl
