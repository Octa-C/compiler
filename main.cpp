#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <pthread.h>
#endif

#include "actions.hpp"
#include "arg_parser.hpp"
#include "diagnostics.hpp"
#include "file_io.hpp"
#include "parse_tree.hpp"
#include "parser.hpp"
#include "scanner.hpp"
#include "sema.hpp"
#include "terminal.hpp"

using octac::lexer::Scanner;
using octac::lexer::Token;
using octac::parser::ParseNode;
using octac::parser::Parser;
using octac::semantic::NoActions;
using octac::semantic::Sema;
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
     * @brief Prints the number of errors and warnings reported so far.
     */
    void summarize(const DiagnosticReporter &reporter) {
        std::cerr << "octacc: " << count(reporter.errorCount(), "error") << ", "
                  << count(reporter.warningCount(), "warning") << '\n';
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
    args.addFlag("fdump-tokens", '\0', "Stop after lexical analysis and print the token stream.",
                 ArgParser::Dashes::One);
    args.addFlag("fdump-parse-tree", '\0', "Stop after parsing and print the parse tree.",
                 ArgParser::Dashes::One);
    args.addOption("output", 'o', "file", "Write the output to <file> instead of standard output.");
    args.addFlag("verbose", 'v', "End with a line that counts the errors and warnings.");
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
    const bool dumpTokens = args.flag("fdump-tokens");
    const bool dumpParseTree = args.flag("fdump-parse-tree");
    const bool verbose = args.flag("verbose");

    if (dumpTokens && dumpParseTree) {
        fatal("options '-fdump-tokens' and '-fdump-parse-tree' cannot be combined");
        return kExitUsage;
    }
    if (outputPath && !dumpTokens && !dumpParseTree) {
        fatal("option '-o' requires '-fdump-tokens' or '-fdump-parse-tree'");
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

    if (dumpTokens) {
        for (const Token &token : tokens) {
            out << token << '\n';
        }
        if (verbose) {
            summarize(reporter);
        }
        return finish(out, outputPath, reporter);
    }

    if (reporter.errorCount() == 0) {
        // the parser runs the semantic actions as it reads each production
        Sema sema(reporter);
        NoActions syntaxOnly;
        octac::semantic::Actions &actions =
            dumpParseTree ? static_cast<octac::semantic::Actions &>(syntaxOnly)
                          : static_cast<octac::semantic::Actions &>(sema);
        Parser parser(tokens, reporter, actions);
        const std::optional<ParseNode> tree = parser.parse();
        if (dumpParseTree && tree) {
            out << *tree;
        }
    }
    if (verbose) {
        summarize(reporter);
    }
    return finish(out, outputPath, reporter);
}

#if defined(__unix__) || defined(__APPLE__)

namespace {

    /// The stack of the thread that compiles. The parser and the destructor of the parse tree
    /// recurse once per list element, so a long program needs far more than the default stack.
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
