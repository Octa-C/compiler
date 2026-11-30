#pragma once

#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

#include "diagnostics.hpp"
#include "scanner.hpp"
#include "sema.hpp"
#include "type.hpp"
#include "unit.hpp"

namespace unit {

    using octac::lexer::Token;
    using octac::semantic::Scalar;
    using octac::semantic::Type;
    using octac::semantic::TypeKind;

    /**
     * @brief Scans a text into tokens, ending with the end of input token.
     */
    inline std::vector<Token> scan(const std::string &text) {
        std::ostringstream sink;
        octac::utils::DiagnosticReporter reporter("scan.oc", text, sink, false);
        octac::lexer::Scanner scanner(text, reporter);
        return scanner.tokenize();
    }

    /**
     * @brief A source text, its tokens, and a reporter that writes its diagnostics to a string.
     *
     * The tokens have real positions in the text, so a diagnostic reported at one of them shows
     * the line it came from.
     */
    class Reported {
    public:
        explicit Reported(std::string source)
            : text(std::move(source)), reporter("t.oc", text, out, false), tokens(scan(text)) {
        }
        Reported(const Reported &) = delete;
        Reported &operator=(const Reported &) = delete;

        /**
         * @brief Returns everything the reporter wrote.
         */
        std::string output() const {
            return out.str();
        }

        std::size_t errors() const {
            return reporter.errorCount();
        }

        std::size_t warnings() const {
            return reporter.warningCount();
        }

        std::string text;                           ///< the source
        std::ostringstream out;                     ///< receives the diagnostics
        octac::utils::DiagnosticReporter reporter;  ///< writes into out
        std::vector<Token> tokens;                  ///< the tokens of the source
    };

    /**
     * @brief A Reported source with a Sema that reports into it.
     */
    class SemaFixture : public Reported {
    public:
        explicit SemaFixture(std::string source) : Reported(std::move(source)), sema(reporter) {
        }

        octac::semantic::Sema sema;
    };

    inline Type scalarOf(Scalar scalar) {
        return octac::semantic::scalarType(scalar);
    }

    inline Type vectorOf(Scalar scalar, std::size_t length) {
        Type type;
        type.kind = TypeKind::Vector;
        type.scalar = scalar;
        type.cols = length;
        return type;
    }

    inline Type matrixOf(Scalar scalar, std::size_t rows, std::size_t cols) {
        Type type;
        type.kind = TypeKind::Matrix;
        type.scalar = scalar;
        type.rows = rows;
        type.cols = cols;
        return type;
    }

    inline Type stringType() {
        Type type;
        type.kind = TypeKind::String;
        return type;
    }

    inline Type errorType() {
        return Type{};
    }

    /**
     * @brief Tells whether a type is the scalar type given.
     */
    inline bool is(const Type &type, Scalar scalar) {
        return type.kind == TypeKind::Scalar && type.scalar == scalar;
    }

}  // namespace unit
