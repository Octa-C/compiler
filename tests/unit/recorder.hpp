#pragma once

#include <string>
#include <vector>

#include "actions.hpp"

namespace unit {

    using octac::lexer::Token;
    using octac::semantic::Outcomes;
    using octac::semantic::Type;

    /**
     * @brief Actions that check nothing and write down every call, in order.
     *
     * A call is written as its name, with the lexeme or the number that matters in parentheses.
     * Every function that returns a type returns the error type, so a test of the parser sees
     * only which actions it calls and in which order.
     */
    class Recorder final : public octac::semantic::Actions {
    public:
        std::vector<std::string> calls;  ///< the calls so far

        /**
         * @brief Returns the calls as one text, separated by spaces.
         */
        std::string text() const {
            std::string result;
            for (const std::string &call : calls) {
                result += result.empty() ? call : " " + call;
            }
            return result;
        }

        /**
         * @brief Tells how many times an action was called, whatever its argument.
         */
        std::size_t count(const std::string &name) const {
            std::size_t total = 0;
            for (const std::string &call : calls) {
                if (call == name || call.compare(0, name.size() + 1, name + "(") == 0) {
                    ++total;
                }
            }
            return total;
        }

        void beginFunction() override {
            calls.push_back("beginFunction");
        }
        void defineFunction(const Token &name, const std::vector<Type> &, const Type &) override {
            calls.push_back("defineFunction(" + name.value + ")");
        }
        void endFunction(const Token &name, const Token &, Outcomes body) override {
            calls.push_back("endFunction(" + name.value + "," + std::to_string(body) + ")");
        }
        void endProgram() override {
            calls.push_back("endProgram");
        }
        void syntaxError() override {
            calls.push_back("syntaxError");
        }
        void enterScope() override {
            calls.push_back("enterScope");
        }
        void exitScope() override {
            calls.push_back("exitScope");
        }
        void enterLoop() override {
            calls.push_back("enterLoop");
        }
        void exitLoop() override {
            calls.push_back("exitLoop");
        }
        Type makeScalar(const Token &name) override {
            calls.push_back("makeScalar(" + name.value + ")");
            return Type{};
        }
        Type makeString() override {
            calls.push_back("makeString");
            return Type{};
        }
        Type makeVector(const Token &, const Token *size) override {
            calls.push_back(size != nullptr ? "makeVector(" + size->value + ")" : "makeVector");
            return Type{};
        }
        Type makeMatrix(const Token &, const Token *rows, const Token *cols) override {
            calls.push_back(rows != nullptr ? "makeMatrix(" + rows->value + "," + cols->value + ")"
                                            : "makeMatrix");
            return Type{};
        }
        Type declareParameter(const Type &, const Token &name) override {
            calls.push_back("declareParameter(" + name.value + ")");
            return Type{};
        }
        void initialize(const Type &, const Token &name, const Token &, const Type &) override {
            calls.push_back("initialize(" + name.value + ")");
        }
        Type forBounds(const Type &, const Token &name, const Token &, const Type &, const Token &,
                       const Type &) override {
            calls.push_back("forBounds(" + name.value + ")");
            return Type{};
        }
        Type forElements(const Type &, const Token &name, const Token &, const Type &) override {
            calls.push_back("forElements(" + name.value + ")");
            return Type{};
        }
        void declareLoopVariable(const Type &, const Token &name) override {
            calls.push_back("declareLoopVariable(" + name.value + ")");
        }
        void unreachable(const Token &) override {
            calls.push_back("unreachable");
        }
        void condition(const Type &, const Token &keyword) override {
            calls.push_back("condition(" + keyword.value + ")");
        }
        Type caseSubject(const Type &, const Token &) override {
            calls.push_back("caseSubject");
            return Type{};
        }
        void enterCaseof(const Type &) override {
            calls.push_back("enterCaseof");
        }
        void exitCaseof() override {
            calls.push_back("exitCaseof");
        }
        void caseLabel(const Token &first, const Token *number) override {
            calls.push_back("caseLabel(" + first.value + (number != nullptr ? number->value : "") +
                            ")");
        }
        void returnStatement(const Type &, const Token &) override {
            calls.push_back("returnStatement");
        }
        Outcomes breakStatement(const Token &) override {
            calls.push_back("breakStatement");
            return octac::semantic::Breaks;
        }
        Outcomes continueStatement(const Token &) override {
            calls.push_back("continueStatement");
            return octac::semantic::Continues;
        }
        void assign(const Type &, const Token &name, const Token &op, const Type &) override {
            calls.push_back("assign(" + name.value + op.value + ")");
        }
        Type literal(const Token &token) override {
            calls.push_back("literal(" + token.value + ")");
            return Type{};
        }
        Type use(const Token &name) override {
            calls.push_back("use(" + name.value + ")");
            return Type{};
        }
        Type call(const Token &name, const std::vector<Type> &arguments) override {
            calls.push_back("call(" + name.value + "," + std::to_string(arguments.size()) + ")");
            return Type{};
        }
        Type subscript(const Type &, const Type &, const Token &) override {
            calls.push_back("subscript");
            return Type{};
        }
        Type transpose(const Type &, const Token &) override {
            calls.push_back("transpose");
            return Type{};
        }
        Type arrayLiteral(const Token &, const std::vector<Type> &elements) override {
            calls.push_back("arrayLiteral(" + std::to_string(elements.size()) + ")");
            return Type{};
        }
        Type logical(const Type &, const Type &, const Token &op) override {
            calls.push_back("logical(" + op.value + ")");
            return Type{};
        }
        Type logicalNot(const Type &, const Token &) override {
            calls.push_back("logicalNot");
            return Type{};
        }
        Type comparison(const Type &, const Type &, const Token &op) override {
            calls.push_back("comparison(" + op.value + ")");
            return Type{};
        }
        Type arithmetic(const Type &, const Type &, const Token &op) override {
            calls.push_back("arithmetic(" + op.value + ")");
            return Type{};
        }
        Type sign(const Type &, const Token &op) override {
            calls.push_back("sign(" + op.value + ")");
            return Type{};
        }
    };

}  // namespace unit
