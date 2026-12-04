#include "sema.hpp"

#include <string>
#include <vector>

namespace octac::semantic {

    using lexer::Token;

    void Sema::beginFunction() {
        functionBroken = false;
        current.clear();
        pending.clear();
    }

    void Sema::defineFunction(const Token &name, const std::vector<Type> &params,
                              const Type &written) {
        Type result = written;
        if (!isSized(result)) {
            error(name, "return type of '" + name.value + "' must have a known size, got '" +
                            typeName(result) + "'");
            result = Type{};
        }
        current = name.value;
        returnType = result;
        if (name.value == "main" &&
            (!params.empty() || result.kind != TypeKind::Scalar || result.scalar != Scalar::I32)) {
            error(name, "'main' must have no parameters and return 'i32'");
        }
        const auto previous = functions.find(name.value);
        if (previous != functions.end()) {
            error(name, "redefinition of function '" + name.value + "'");
            reporter.note(previous->second.line, previous->second.column, name.value.size(),
                          "'" + name.value + "' was first defined here");
            return;
        }
        functions.emplace(name.value, Function{params, result, name.line, name.column});

        emitFunctionStart(name, result);
    }

    void Sema::endFunction(const Token &name, const Token &closing, Outcomes body) {
        end = closing;
        // main is allowed to end without a return: it then returns 0
        if ((body & Next) != 0 && name.value != "main") {
            warning(closing, "control reaches the end of function '" + name.value +
                                 "' without returning a value; it returns the zero value of '" +
                                 typeName(returnType) + "'");
        }
        current.clear();
        if (emitting()) {
            emitFunctionEnd();
        }
    }

    void Sema::endProgram() {
        if (!headerBroken && end.line != 0 && functions.count("main") == 0) {
            error(end, "program has no 'main' function");
        }
    }

    Type Sema::declareParameter(const Type &type, const Token &name) {
        if (!isSized(type)) {
            error(name, "parameter '" + name.value + "' must have a known size, got '" +
                            typeName(type) + "'");
            declare(Type{}, name, SymbolKind::Parameter);
            return Type{};
        }
        declare(type, name, SymbolKind::Parameter);
        pending.push_back(PendingParam{type, name});
        return type;
    }

}  // namespace octac::semantic
