#include <sstream>

#include "diagnostics.hpp"
#include "unit.hpp"

using octac::utils::DiagnosticReporter;
using octac::utils::Severity;

TEST(diagnostics_an_error_shows_its_line_and_a_marker) {
    const std::string text = "i32 x = ;\n";
    std::ostringstream out;
    DiagnosticReporter reporter("main.oc", text, out, false);
    reporter.error(1, 9, 1, "expected an expression but found ';'");
    CHECK_EQ(out.str(), "main.oc:1:9: error: expected an expression but found ';'\n"
                        " 1 | i32 x = ;\n"
                        "   |         ^\n");
}

TEST(diagnostics_a_longer_lexeme_is_underlined_with_tildes) {
    const std::string text = "i32 abc = 1;\n";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    reporter.error(1, 5, 3, "message");
    CHECK_CONTAINS(out.str(), "   |     ^~~\n");
}

TEST(diagnostics_the_gutter_fits_the_line_number) {
    std::string text;
    for (int i = 0; i < 11; ++i) {
        text += "line\n";
    }
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    reporter.error(11, 1, 4, "message");
    CHECK_CONTAINS(out.str(), "f.oc:11:1: error: message\n");
    CHECK_CONTAINS(out.str(), " 11 | line\n");
    CHECK_CONTAINS(out.str(), "    | ^~~~\n");
}

TEST(diagnostics_the_marker_is_on_the_line_of_the_diagnostic) {
    const std::string text = "first\nsecond\nthird\n";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    reporter.warning(2, 3, 1, "here");
    CHECK_CONTAINS(out.str(), " 2 | second\n");
    CHECK_CONTAINS(out.str(), "f.oc:2:3: warning: here\n");
}

TEST(diagnostics_a_line_without_a_final_new_line_is_shown) {
    const std::string text = "abc";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    reporter.error(1, 1, 1, "message");
    CHECK_CONTAINS(out.str(), " 1 | abc\n");
}

TEST(diagnostics_the_severity_decides_the_word) {
    const std::string text = "x\n";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    reporter.report(Severity::Note, 1, 1, 1, "a note");
    reporter.report(Severity::Warning, 1, 1, 1, "a warning");
    reporter.report(Severity::Error, 1, 1, 1, "an error");
    CHECK_CONTAINS(out.str(), "note: a note");
    CHECK_CONTAINS(out.str(), "warning: a warning");
    CHECK_CONTAINS(out.str(), "error: an error");
}

TEST(diagnostics_errors_and_warnings_are_counted_but_notes_are_not) {
    const std::string text = "x\n";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    CHECK_EQ(reporter.errorCount(), 0u);
    CHECK_EQ(reporter.warningCount(), 0u);
    reporter.error(1, 1, 1, "e");
    reporter.error(1, 1, 1, "e");
    reporter.warning(1, 1, 1, "w");
    reporter.note(1, 1, 1, "n");
    CHECK_EQ(reporter.errorCount(), 2u);
    CHECK_EQ(reporter.warningCount(), 1u);
}

TEST(diagnostics_plain_output_has_no_escape_codes) {
    const std::string text = "x\n";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    reporter.error(1, 1, 1, "message");
    CHECK(out.str().find('\x1b') == std::string::npos);
}

TEST(diagnostics_colored_output_has_escape_codes) {
    const std::string text = "x\n";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, true);
    reporter.error(1, 1, 1, "message");
    CHECK(out.str().find('\x1b') != std::string::npos);
}

TEST(diagnostics_a_position_outside_the_text_does_not_crash) {
    const std::string text = "x\n";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    reporter.error(50, 1, 1, "far away");
    reporter.error(0, 0, 0, "nowhere");
    CHECK_EQ(reporter.errorCount(), 2u);
}

TEST(diagnostics_a_tab_before_the_marker_keeps_the_marker_in_line) {
    const std::string text = "\tx = 1;\n";
    std::ostringstream out;
    DiagnosticReporter reporter("f.oc", text, out, false);
    reporter.error(1, 2, 1, "message");
    CHECK_CONTAINS(out.str(), "^");
}
