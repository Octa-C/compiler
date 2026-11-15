#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <pthread.h>
#endif

#include "analyzer.hpp"
#include "arg_parser.hpp"
#include "diagnostics.hpp"
#include "file_io.hpp"
#include "parse_tree.hpp"
#include "parser.hpp"
#include "scanner.hpp"
#include "terminal.hpp"

using octac::lexer::Scanner;
using octac::lexer::Token;
using octac::parser::ParseNode;
using octac::parser::Parser;
using octac::combined::Analyzer;
using octac::utils::ArgParser;
using octac::utils::DiagnosticReporter;

namespace {

    constexpr int kExitErrors = 1;
    constexpr int kExitUsage = 2;

    /**
     * @brief Prints a driver level error, one that is not tied to a position in the source.
     */
    void fatal(const std::string &message) {
        std::cerr << "octacc: error: " << message << '\n';
    }

    /**
     * @brief Writes a count with the right plural, such as "1 warning" or "2 warnings".
     */
    std::string count(std::size_t number, const std::string &what) {
        return std::to_string(number) + " " + what + (number == 1 ? "" : "s");
    }

    /**
     * @brief Flushes the output stream and picks the exit code.
     *
     * @param out The stream the output was written to.
     * @param outputPath The output file, if one was given, for the error message.
     * @param reporter The reporter whose error count decides the exit code.
     * @return kExitUsage if the output could not be written, kExitErrors if any diagnostic was
     *         an error, otherwise 0.
     */
    int finish(std::ostream &out, const std::optional<std::string> &outputPath,
               const DiagnosticReporter &reporter) {
        out.flush();
        if (!out) {
            fatal("cannot write '" + outputPath.value_or("standard output") + "'");
            return kExitUsage;
        }
        return reporter.errorCount() > 0 ? kExitErrors : 0;
    }

}  // namespace

static int run(int argc, char **argv) {
    ArgParser args("octacc", "The OctaC compiler.");
    args.addFlag("emit-tokens", '\0', "Stop after lexical analysis and print the token stream.");
    args.addFlag("emit-parse-tree", '\0', "Stop after parsing and print the parse tree.");
    args.addOption("output", 'o', "file", "Write the output to <file> instead of standard output.");
    args.addFlag("report", '\0',
                 "End with one line that names the kind of errors found, or says that the "
                 "semantic analysis succeeded.");
    args.addPositional("input", "The OctaC source file to compile.");

    switch (args.parse(argc, argv)) {
    case ArgParser::Status::Ok:   break;
    case ArgParser::Status::Help: std::cout << args.help(); return 0;
    case ArgParser::Status::Error:
        fatal(args.error());
        std::cerr << args.usage() << '\n';
        return kExitUsage;
    }

    const std::string &inputPath = args.positional("input");
    const std::optional<std::string> outputPath = args.option("output");
    const bool emitTokens = args.flag("emit-tokens");
    const bool emitParseTree = args.flag("emit-parse-tree");
    const bool report = args.flag("report");

    if (emitTokens && emitParseTree) {
        fatal("options '--emit-tokens' and '--emit-parse-tree' cannot be combined");
        return kExitUsage;
    }
    if (report && (emitTokens || emitParseTree)) {
        fatal("option '--report' cannot be combined with '--emit-tokens' or '--emit-parse-tree'");
        return kExitUsage;
    }
    if (outputPath && !emitTokens && !emitParseTree) {
        fatal("option '--output' requires '--emit-tokens' or '--emit-parse-tree'");
        return kExitUsage;
    }

    const std::optional<std::string> source = octac::utils::readFile(inputPath);
    if (!source) {
        fatal("cannot read '" + inputPath + "'");
        return kExitUsage;
    }

    std::ofstream outputFile;
    if (outputPath) {
        outputFile.open(*outputPath);
        if (!outputFile) {
            fatal("cannot open '" + *outputPath + "' for writing");
            return kExitUsage;
        }
    }
    std::ostream &out = outputPath ? static_cast<std::ostream &>(outputFile) : std::cout;

    DiagnosticReporter reporter(inputPath, *source, std::cerr, octac::utils::stderrSupportsColor());
    Scanner scanner(*source, reporter);
    const std::vector<Token> tokens = scanner.tokenize();

    if (emitTokens) {
        for (const Token &token : tokens) {
            out << token << '\n';
        }
        return finish(out, outputPath, reporter);
    }

    if (reporter.errorCount() > 0) {
        if (report) {
            std::cerr << "octacc: " << count(reporter.errorCount(), "lexical error")
                      << "; the program was not parsed\n";
        }
        return kExitErrors;
    }

    if (emitParseTree) {
        Parser parser(tokens, reporter);
        const std::optional<ParseNode> tree = parser.parse();
        if (tree) {
            out << *tree;
        }
        return finish(out, outputPath, reporter);
    }

    // one pass: the parser runs the semantic actions as it reads each production
    Analyzer analyzer(tokens, reporter);
    const bool parsed = analyzer.analyze();
    if (report) {
        // the phases never mix: after a syntax error the semantic diagnostics are dropped
        if (!parsed) {
            std::cerr << "octacc: " << count(reporter.errorCount(), "syntax error")
                      << "; semantic analysis was not run\n";
        } else if (reporter.errorCount() > 0) {
            std::cerr << "octacc: " << count(reporter.errorCount(), "semantic error") << ", "
                      << count(reporter.warningCount(), "warning") << '\n';
        } else {
            out << "octacc: semantic analysis succeeded, "
                << count(reporter.warningCount(), "warning") << '\n';
        }
    }
    return finish(out, outputPath, reporter);
}

#if defined(__unix__) || defined(__APPLE__)

namespace {

    /// The stack of the thread that compiles. The parse tree, the checker and the destructor of the
    /// tree recurse once per list element, so a long program needs far more than the default stack.
    constexpr std::size_t kStackBytes = std::size_t{1} << 30;

    struct Job {
        int argc;
        char **argv;
        int status;
    };

    void *runJob(void *data) {
        Job *job = static_cast<Job *>(data);
        job->status = run(job->argc, job->argv);
        return nullptr;
    }

}  // namespace

int main(int argc, char **argv) {
    Job job{argc, argv, 0};
    pthread_attr_t attributes;
    pthread_t thread;
    if (pthread_attr_init(&attributes) == 0 &&
        pthread_attr_setstacksize(&attributes, kStackBytes) == 0 &&
        pthread_create(&thread, &attributes, runJob, &job) == 0) {
        pthread_join(thread, nullptr);
        return job.status;
    }
    return run(argc, argv);
}

#else

int main(int argc, char **argv) {
    return run(argc, argv);
}

#endif
