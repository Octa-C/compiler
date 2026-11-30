#include <string>
#include <vector>

#include "arg_parser.hpp"
#include "unit.hpp"

using octac::utils::ArgParser;
using Status = ArgParser::Status;

namespace {

    /**
     * A parser like the one of the compiler, with a flag, an option and one input.
     */
    ArgParser makeParser() {
        ArgParser args("prog", "A test program.");
        args.addFlag("fdump-tokens", '\0', "Print the tokens.", ArgParser::Dashes::One);
        args.addFlag("verbose", 'v', "Say more.");
        args.addOption("output", 'o', "file", "Write to <file>.");
        args.addPositional("input", "The input file.");
        return args;
    }

    /**
     * Runs parse on the arguments after the program name.
     */
    Status parseArgs(ArgParser &args, const std::vector<std::string> &words) {
        std::vector<const char *> argv{"prog"};
        for (const std::string &word : words) {
            argv.push_back(word.c_str());
        }
        return args.parse(static_cast<int>(argv.size()), argv.data());
    }

}  // namespace

TEST(args_the_input_is_read) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"a.oc"}) == Status::Ok);
    CHECK_EQ(args.positional("input"), "a.oc");
    CHECK(!args.flag("verbose"));
    CHECK(!args.option("output").has_value());
}

TEST(args_a_flag_is_set_when_it_is_given) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"-fdump-tokens", "a.oc"}) == Status::Ok);
    CHECK(args.flag("fdump-tokens"));
}

TEST(args_a_flag_has_a_short_and_a_long_name) {
    ArgParser a = makeParser();
    CHECK(parseArgs(a, {"-v", "a.oc"}) == Status::Ok);
    CHECK(a.flag("verbose"));
    ArgParser b = makeParser();
    CHECK(parseArgs(b, {"--verbose", "a.oc"}) == Status::Ok);
    CHECK(b.flag("verbose"));
}

TEST(args_an_option_takes_the_next_word) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"-o", "out", "a.oc"}) == Status::Ok);
    CHECK_EQ(args.option("output").value(), "out");
}

TEST(args_an_option_can_be_given_with_an_equals_sign) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"--output=out", "a.oc"}) == Status::Ok);
    CHECK_EQ(args.option("output").value(), "out");
}

TEST(args_options_can_follow_the_input) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"a.oc", "-o", "out", "-v"}) == Status::Ok);
    CHECK_EQ(args.positional("input"), "a.oc");
    CHECK_EQ(args.option("output").value(), "out");
    CHECK(args.flag("verbose"));
}

TEST(args_a_flag_written_with_one_dash_is_not_accepted_with_two) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"--fdump-tokens", "a.oc"}) == Status::Error);
    CHECK_EQ(args.error(), "unknown option '--fdump-tokens'");
}

TEST(args_a_flag_written_with_two_dashes_is_not_accepted_with_one) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"-verbose", "a.oc"}) == Status::Error);
}

TEST(args_help_is_reported_before_other_errors) {
    ArgParser a = makeParser();
    CHECK(parseArgs(a, {"--help"}) == Status::Help);
    ArgParser b = makeParser();
    CHECK(parseArgs(b, {"-h"}) == Status::Help);
}

TEST(args_a_missing_input_is_an_error) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {}) == Status::Error);
    CHECK_EQ(args.error(), "missing argument '<input>'");
}

TEST(args_an_unexpected_second_input_is_an_error) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"a.oc", "b.oc"}) == Status::Error);
    CHECK_EQ(args.error(), "unexpected argument 'b.oc'");
}

TEST(args_an_unknown_option_is_an_error) {
    ArgParser a = makeParser();
    CHECK(parseArgs(a, {"--bogus", "a.oc"}) == Status::Error);
    CHECK_EQ(a.error(), "unknown option '--bogus'");
    ArgParser b = makeParser();
    CHECK(parseArgs(b, {"-z", "a.oc"}) == Status::Error);
    CHECK_EQ(b.error(), "unknown option '-z'");
}

TEST(args_an_option_without_a_value_is_an_error) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"a.oc", "-o"}) == Status::Error);
    CHECK_EQ(args.error(), "option '-o' requires a value");
}

TEST(args_a_flag_with_a_value_is_an_error) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"-fdump-tokens=yes", "a.oc"}) == Status::Error);
    CHECK_EQ(args.error(), "option '-fdump-tokens' does not take a value");
}

TEST(args_an_option_given_twice_is_an_error) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"-o", "a", "-o", "b", "x.oc"}) == Status::Error);
    CHECK_EQ(args.error(), "option '-o' given more than once");
}

TEST(args_a_parser_can_be_used_again) {
    ArgParser args = makeParser();
    CHECK(parseArgs(args, {"-v", "-o", "out", "a.oc"}) == Status::Ok);
    CHECK(parseArgs(args, {"b.oc"}) == Status::Ok);
    CHECK_EQ(args.positional("input"), "b.oc");
    CHECK(!args.flag("verbose"));
    CHECK(!args.option("output").has_value());
}

TEST(args_the_usage_names_the_program_and_the_input) {
    const ArgParser args = makeParser();
    CHECK_CONTAINS(args.usage(), "usage: prog [options] <input>");
}

TEST(args_the_help_lists_every_argument) {
    const ArgParser args = makeParser();
    const std::string help = args.help();
    CHECK_CONTAINS(help, "A test program.");
    CHECK_CONTAINS(help, "-fdump-tokens");
    CHECK_CONTAINS(help, "Print the tokens.");
    CHECK_CONTAINS(help, "-v, --verbose");
    CHECK_CONTAINS(help, "-o, --output <file>");
    CHECK_CONTAINS(help, "<input>");
    CHECK_CONTAINS(help, "The input file.");
}
