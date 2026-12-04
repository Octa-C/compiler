#include "sema.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace octac::semantic {

    using lexer::Token;

    namespace {

        /**
         * @brief Gives a variable the sizes of the value it was initialized with.
         *
         * @param declared The declared type.
         * @param value The type of the initial value.
         * @return @p declared with each size that is not written taken from @p value.
         */
        Type withSizes(const Type &declared, const Type &value) {
            if (isArray(declared) && sameShape(declared, value)) {
                return merge(declared, value);
            }
            return declared;
        }

        /**
         * @brief Tells whether a case label can be compared with the value of a caseof.
         *
         * @param subject The type of the value of the caseof.
         * @param label The type of the label.
         * @return true if both are strings, or neither is a string and both or neither are bool.
         */
        bool comparable(const Type &subject, const Type &label) {
            if (subject.kind == TypeKind::String || label.kind == TypeKind::String) {
                return subject.kind == label.kind;
            }
            return isBool(subject) == isBool(label);
        }

        /**
         * @brief Gives the value of a constant as a double.
         */
        double real(const Constant &value) {
            return value.real ? value.number : static_cast<double>(value.integer);
        }

    }  // namespace

    // ---------------------------------------------------------------- declarations

    void Sema::initialize(const Type &declared, const Token &name, const Token &op,
                          const Value &value) {
        if (op.value != "=") {
            error(op, "'" + op.value + "' cannot be used in a declaration");
        } else {
            convert(value.type, declared, name,
                    Context{Context::Kind::Initialization, name.value, 0});
        }
        // a size that the initial value does not give is unknown, and nothing is checked on it
        const Type stored = withSizes(declared, value.type);
        const bool known = isSized(stored) && !isError(stored);
        declare(known ? stored : Type{}, name, SymbolKind::Variable);
        if (known && emitting()) {
            emitVariable(stored, name, value);
        }
    }

    void Sema::assign(const Value &target, const Token &name, const Token &op, const Value &value) {
        // x += e is checked as x = x + e
        const Type stored =
            op.value == "=" ? value.type : binary(operatorOf(op), target.type, value.type, op);
        convert(stored, target.type, name, Context{Context::Kind::Assignment, name.value, 0});
        if (emitting() && target.ir != ir::kNone) {
            emitAssign(target, op, value, stored);
        }
    }

    // ---------------------------------------------------------------- if

    void Sema::checkCondition(const Type &type, const Token &keyword) {
        if (isError(type) || isBool(type)) {
            return;
        }
        error(keyword, "condition must be 'bool', got '" + typeName(type) + "'");
    }

    void Sema::beginIf() {
        ifs.push_back(IfContext{});
        if (emitting()) {
            emitIfStart(ifs.back());
        }
    }

    void Sema::ifCondition(const Value &condition, const Token &keyword) {
        checkCondition(condition.type, keyword);
        if (emitting() && !ifs.empty()) {
            emitIfCondition(condition, ifs.back());
        }
    }

    void Sema::endBranch() {
        if (emitting() && !ifs.empty()) {
            emitBranchEnd(ifs.back());
        }
    }

    void Sema::endIf() {
        if (ifs.empty()) {
            return;
        }
        const IfContext context = ifs.back();
        ifs.pop_back();
        if (emitting()) {
            emitIfEnd(context);
        }
    }

    // ---------------------------------------------------------------- loops

    void Sema::enterLoop() {
        targets.emplace_back();
    }

    void Sema::exitLoop() {
        targets.pop_back();
    }

    bool Sema::inEmittedLoop() const {
        return !targets.empty() && targets.back().exit != ir::kNone;
    }

    void Sema::beginUntil() {
        if (emitting() && !targets.empty()) {
            emitUntilStart(targets.back());
        }
    }

    void Sema::untilCondition(const Value &condition, const Token &keyword) {
        checkCondition(condition.type, keyword);
        if (emitting() && inEmittedLoop()) {
            emitUntilCondition(condition, targets.back());
        }
    }

    void Sema::beginDo() {
        if (emitting() && !targets.empty()) {
            emitDoStart(targets.back());
        }
    }

    void Sema::endDoBody() {
        if (emitting() && inEmittedLoop()) {
            emitDoBodyEnd(targets.back());
        }
    }

    void Sema::doCondition(const Value &condition, const Token &keyword) {
        checkCondition(condition.type, keyword);
        if (emitting() && inEmittedLoop()) {
            emitDoCondition(condition, targets.back());
        }
    }

    void Sema::endLoop() {
        if (emitting() && inEmittedLoop()) {
            emitLoopEnd(targets.back());
        }
    }

    Type Sema::forBounds(const Type &declared, const Token &name, const Token &op,
                         const Value &first, const Token &ellipsis, const Value &last) {
        // FOR ( T i = a ... b ) counts from a to b, so i must be an integer
        const bool plain = op.value == "=";
        if (!plain) {
            error(op, "'" + op.value + "' cannot be used in a declaration");
        }
        if (!isInteger(declared)) {
            error(name, "loop variable '" + name.value + "' must have an integer type, got '" +
                            typeName(declared) + "'");
        } else if (plain) {
            const Context context{Context::Kind::Bound, name.value, 0};
            convert(first.type, declared, op, context);
            convert(last.type, declared, ellipsis, context);
        }

        if (emitting() && isInteger(declared) && !targets.empty()) {
            emitForBounds(declared, first, last, targets.back());
        }
        return declared;
    }

    Type Sema::forElements(const Type &declared, const Token &name, const Token &in,
                           const Value &collection) {
        // FOR ( T x IN a ) takes each element of a vector, or each row of a matrix
        if (isArray(collection.type)) {
            // the variable takes every element, so every constant of the collection is checked
            const Type each = element(collection.type);
            convert(each, collection.type.values, declared, name,
                    Context{Context::Kind::LoopVariable, name.value, 0});
            if (emitting() && !targets.empty()) {
                emitForElements(collection, targets.back());
            }
            return withSizes(declared, each);
        }
        if (!isError(collection.type)) {
            error(in, "cannot loop over '" + typeName(collection.type) + "'");
        }
        return isSized(declared) ? declared : Type{};
    }

    void Sema::declareLoopVariable(const Type &type, const Token &name) {
        declare(type, name, SymbolKind::Variable);
        if (emitting() && !targets.empty() && targets.back().kind == Target::Kind::For &&
            !isError(type)) {
            beginFor(type, name);
        }
    }

    // ---------------------------------------------------------------- caseof

    Value Sema::caseSubject(const Value &value, const Token &keyword) {
        if (!isError(value.type) && value.type.kind != TypeKind::Scalar &&
            value.type.kind != TypeKind::String) {
            error(keyword,
                  "caseof value must be a scalar or a string, got '" + typeName(value.type) + "'");
            return Value{};  // the labels cannot be checked against it
        }
        return value;
    }

    void Sema::enterCaseof(const Value &subject) {
        Caseof frame;
        frame.subject = subject.type;
        Target target;
        target.kind = Target::Kind::Caseof;

        if (emitting() && !isError(subject.type)) {
            emitCaseofStart(subject, frame, target);
        }
        caseofs.push_back(std::move(frame));
        targets.push_back(target);
    }

    void Sema::caseLabel(const Token &first, const Token *number) {
        const std::string text = number != nullptr ? first.value + number->value : first.value;
        const Type type = literal(number != nullptr ? *number : first).type;
        const bool negative = number != nullptr && first.value == "-";
        Caseof &caseof = caseofs.back();
        const Type &subject = caseof.subject;

        if (isError(subject) || isError(type)) {
            return;
        }
        const bool floatForInteger = isInteger(subject) && isNumber(type) && isFloat(type.scalar);
        if (!comparable(subject, type) || floatForInteger) {
            reporter.error(first.line, first.column, text.size(),
                           "case label '" + text + "' cannot be compared with '" +
                               typeName(subject) + "'");
            return;
        }

        Constant value;
        if (subject.kind != TypeKind::String) {
            value = type.values[0];
            if (negative) {
                value.integer = -value.integer;
                value.number = -value.number;
            }
        }
        recordLabel(first, text, value, caseof);

        if (emitting() && caseof.value != ir::kNone) {
            emitCaseTest(text, value, caseof);
        }
    }

    void Sema::recordLabel(const Token &first, const std::string &text, const Constant &value,
                           Caseof &caseof) {
        const Type &subject = caseof.subject;
        const std::size_t length = text.size();

        // a label is a duplicate when an earlier label of the same caseof has the same value
        const auto remember = [&](auto &seen, const auto &key) {
            const auto previous = seen.find(key);
            if (previous == seen.end()) {
                seen.emplace(key, Label{first, length});
                return;
            }
            reporter.error(first.line, first.column, length, "duplicate case label '" + text + "'");
            reporter.note(previous->second.token.line, previous->second.token.column,
                          previous->second.length, "first used here");
        };

        if (subject.kind == TypeKind::String) {
            remember(caseof.strings, text);
            return;
        }
        if (isBool(subject)) {
            remember(caseof.integers, value.integer);
            return;
        }

        if (!fits(value, subject.scalar)) {
            reporter.warning(first.line, first.column, length,
                             "constant " + constantText(value) + " does not fit in '" +
                                 typeName(subject) + "' in case label");
        }
        if (isFloat(subject.scalar)) {
            // compared as reals, so 1 and 1.0 are the same label, and so are 0.0 and -0.0
            const double exact = real(value);
            remember(caseof.reals, exact == 0.0 ? 0.0 : exact);
        } else {
            remember(caseof.integers, value.integer);
        }
    }

    void Sema::endCase() {
        if (emitting() && inEmittedLoop()) {
            emitCaseEnd(targets.back(), caseofs.back());
        }
    }

    void Sema::exitCaseof() {
        const Target target = targets.back();
        if (emitting() && target.exit != ir::kNone) {
            emitCaseofEnd(target);
        }
        targets.pop_back();
        caseofs.pop_back();
    }

    // ---------------------------------------------------------------- jumps

    void Sema::returnStatement(const Value &value, const Token &keyword) {
        convert(value.type, returnType, keyword, Context{Context::Kind::Return, current, 0});
        if (emitting() && !isError(returnType)) {
            emitReturn(value);
        }
    }

    Outcomes Sema::breakStatement(const Token &keyword) {
        if (targets.empty()) {
            error(keyword, "'break' is not inside a loop or caseof");
            return Next;
        }
        if (emitting() && targets.back().exit != ir::kNone) {
            emitJump(targets.back().exit);
        }
        return Breaks;
    }

    Outcomes Sema::continueStatement(const Token &keyword) {
        const auto loop = std::find_if(targets.rbegin(), targets.rend(), [](const Target &t) {
            return t.kind != Target::Kind::Caseof;
        });
        if (loop == targets.rend()) {
            error(keyword, "'continue' is not inside a loop");
            return Next;
        }
        if (emitting() && loop->latch != ir::kNone) {
            emitJump(loop->latch);
        }
        return Continues;
    }

    void Sema::unreachable(const Token &first) {
        warning(first, "unreachable code");
    }

}  // namespace octac::semantic
