"""
Tests for the command line of the compiler driver: help, usage errors, options and output files.
"""

import subprocess
from pathlib import Path

import pytest

EXAMPLES = Path(__file__).resolve().parents[2] / "examples"
SOURCE = "i32 x = 1;\n"
SOURCE_TOKENS = [
    "<SCALAR, i32>",
    "<IDENTIFIER, x>",
    "<ASSIGNMENT, =>",
    "<INT, 1>",
    "<SEMICOLON,>",
    "<COMPILER_EOF,>",
]


def run(compiler, *args, cwd=None):
    return subprocess.run(
        [str(compiler), *args], cwd=cwd, capture_output=True, text=True, encoding="utf-8"
    )


@pytest.fixture
def source(tmp_path):
    path = tmp_path / "prog.oc"
    path.write_text(SOURCE, encoding="utf-8")
    return path


def test_help_lists_every_argument(compiler):
    for flag in ("--help", "-h"):
        proc = run(compiler, flag)
        assert proc.returncode == 0
        assert proc.stdout.startswith("usage: octacc [options] <input>")
        for text in ("-fdump-tokens", "-fdump-ir", "-o, --output <file>", "<input>"):
            assert text in proc.stdout


def test_dump_tokens_prints_the_token_stream(compiler, source):
    proc = run(compiler, "-fdump-tokens", str(source))
    assert proc.returncode == 0
    assert proc.stdout.splitlines() == SOURCE_TOKENS
    assert proc.stderr == ""


def test_without_a_dump_flag_nothing_is_printed(compiler, tmp_path):
    path = tmp_path / "prog.oc"
    path.write_text("function main() -> i32 {\n    return 0;\n}\n", encoding="utf-8")
    proc = run(compiler, str(path))
    assert proc.returncode == 0
    assert proc.stdout == ""
    assert proc.stderr == ""


@pytest.mark.parametrize("spelling", ["-o", "--output"])
def test_output_option_writes_to_a_file(compiler, source, tmp_path, spelling):
    out = tmp_path / "tokens.txt"
    proc = run(compiler, "-fdump-tokens", spelling, str(out), str(source))
    assert proc.returncode == 0
    assert proc.stdout == ""
    assert out.read_text(encoding="utf-8").splitlines() == SOURCE_TOKENS


def test_options_may_follow_the_input_and_use_equals(compiler, source, tmp_path):
    out = tmp_path / "tokens.txt"
    proc = run(compiler, str(source), "-fdump-tokens", f"--output={out}")
    assert proc.returncode == 0
    assert out.read_text(encoding="utf-8").splitlines() == SOURCE_TOKENS


def test_double_dash_ends_option_parsing(compiler, tmp_path):
    path = tmp_path / "-odd.oc"
    path.write_text(SOURCE, encoding="utf-8")
    proc = run(compiler, "-fdump-tokens", "--", "-odd.oc", cwd=tmp_path)
    assert proc.returncode == 0
    assert proc.stdout.splitlines() == SOURCE_TOKENS


@pytest.mark.parametrize(
    "args, message",
    [
        ([], "missing argument '<input>'"),
        (["--bogus", "x.oc"], "unknown option '--bogus'"),
        (["-z", "x.oc"], "unknown option '-z'"),
        (["a.oc", "b.oc"], "unexpected argument 'b.oc'"),
        (["x.oc", "-o"], "option '-o' requires a value"),
        (["-fdump-tokens=yes", "x.oc"], "option '-fdump-tokens' does not take a value"),
        (["-o", "a", "-o", "b", "x.oc"], "option '-o' given more than once"),
        (["-o", "a", "x.oc"], "option '-o' requires '-fdump-tokens' or '-fdump-ir'"),
    ],
)
def test_usage_errors_exit_with_2(compiler, args, message):
    proc = run(compiler, *args)
    assert proc.returncode == 2
    assert message in proc.stderr
    assert proc.stdout == ""


def test_missing_input_file(compiler, tmp_path):
    proc = run(compiler, "-fdump-tokens", str(tmp_path / "absent.oc"))
    assert proc.returncode == 2
    assert "cannot read" in proc.stderr


def test_unwritable_output_file(compiler, source, tmp_path):
    proc = run(compiler, "-fdump-tokens", "-o", str(tmp_path / "no" / "dir" / "t"), str(source))
    assert proc.returncode == 2
    assert "cannot open" in proc.stderr


def test_lexical_errors_exit_with_1_and_still_dump_tokens(compiler, tmp_path):
    path = tmp_path / "bad.oc"
    path.write_text("i32 x = 1 @ 2;\n", encoding="utf-8")
    proc = run(compiler, "-fdump-tokens", str(path))
    assert proc.returncode == 1
    assert "<COMPILER_ERROR,>" in proc.stdout
    assert "unrecognized lexeme '@'" in proc.stderr


def test_lexical_errors_exit_with_1_without_dump_tokens(compiler, tmp_path):
    path = tmp_path / "bad.oc"
    path.write_text("@\n", encoding="utf-8")
    proc = run(compiler, str(path))
    assert proc.returncode == 1
    assert proc.stdout == ""


def test_syntax_errors_exit_with_1(compiler, tmp_path):
    path = tmp_path / "bad.oc"
    path.write_text("function main() -> i32 {\n    i32 x = ;\n}\n", encoding="utf-8")
    proc = run(compiler, str(path))
    assert proc.returncode == 1
    assert proc.stdout == ""
    assert "expected an expression but found ';'" in proc.stderr


def test_without_a_dump_flag_syntax_errors_still_exit_with_1(compiler, tmp_path):
    path = tmp_path / "bad.oc"
    path.write_text("function main() -> i32 {\n", encoding="utf-8")
    proc = run(compiler, str(path))
    assert proc.returncode == 1
    assert proc.stdout == ""


def test_lexical_errors_stop_before_parsing(compiler, tmp_path):
    path = tmp_path / "bad.oc"
    path.write_text("function main() -> i32 { @ }\n", encoding="utf-8")
    proc = run(compiler, str(path))
    assert proc.returncode == 1
    assert "unrecognized lexeme" in proc.stderr
    assert "expected" not in proc.stderr


def write(tmp_path, text):
    path = tmp_path / "prog.oc"
    path.write_text(text, encoding="utf-8")
    return path


def test_verbose_counts_the_errors_and_warnings_of_a_valid_program(compiler, tmp_path):
    path = write(tmp_path, "function main() -> i32 {\n    return 0;\n}\n")
    for flag in ("-v", "--verbose"):
        proc = run(compiler, flag, str(path))
        assert proc.returncode == 0
        assert proc.stdout == ""
        assert proc.stderr == "octacc: 0 errors, 0 warnings\n"


def test_verbose_counts_semantic_errors(compiler, tmp_path):
    path = write(tmp_path, "function main() -> i32 {\n    i32 a = b;\n    return 0;\n}\n")
    proc = run(compiler, "-v", str(path))
    assert proc.returncode == 1
    assert proc.stderr.splitlines()[-1] == "octacc: 1 error, 0 warnings"


def test_verbose_counts_syntax_errors(compiler, tmp_path):
    path = write(tmp_path, "function main() -> i32 {\n    i32 a = ;\n    return 0;\n}\n")
    proc = run(compiler, "-v", str(path))
    assert proc.returncode == 1
    assert proc.stderr.splitlines()[-1] == "octacc: 1 error, 0 warnings"


def test_verbose_counts_lexical_errors(compiler, tmp_path):
    path = write(tmp_path, "function main() -> i32 {\n    i32 a = 1 # 2;\n    return 0;\n}\n")
    proc = run(compiler, "-v", str(path))
    assert proc.returncode == 1
    assert proc.stderr.splitlines()[-1] == "octacc: 1 error, 0 warnings"


def test_verbose_can_follow_a_dump_flag(compiler, source):
    proc = run(compiler, "-v", "-fdump-tokens", str(source))
    assert proc.returncode == 0
    assert proc.stdout.splitlines() == SOURCE_TOKENS
    assert proc.stderr == "octacc: 0 errors, 0 warnings\n"


@pytest.mark.parametrize("spelling", ["--fdump-tokens", "--fdump-ir"])
def test_dump_flags_are_written_with_one_dash(compiler, source, spelling):
    proc = run(compiler, spelling, str(source))
    assert proc.returncode == 2
    assert f"unknown option '{spelling}'" in proc.stderr


def test_semantic_errors_are_reported_in_source_order_with_syntax_errors(compiler, tmp_path):
    text = (
        "function main() -> i32 {\n"
        "    bool a = 1;\n"
        "    i32 b = ;\n"
        "    bool c = 2;\n"
        "    return 0;\n"
        "}\n"
    )
    proc = run(compiler, str(write(tmp_path, text)))
    assert proc.returncode == 1
    lines = [line for line in proc.stderr.splitlines() if ": error: " in line]
    assert [line.split(": error: ")[1].split(" ")[0] for line in lines] == [
        "cannot",
        "expected",
        "cannot",
    ]


def test_a_skipped_declaration_does_not_cause_an_undeclared_error(compiler, tmp_path):
    text = "function main() -> i32 {\n    i32 a = ;\n    i32 b = a;\n    return 0;\n}\n"
    proc = run(compiler, str(write(tmp_path, text)))
    assert proc.returncode == 1
    assert [line for line in proc.stderr.splitlines() if ": error: " in line] == [
        proc.stderr.splitlines()[0]
    ]
    assert "expected an expression" in proc.stderr
    assert "undeclared" not in proc.stderr


@pytest.mark.parametrize("name", ["array_passing.oc", "matrix_multiply.oc", "type_conversion.oc"])
def test_every_valid_example_compiles_without_diagnostics(compiler, name):
    proc = run(compiler, str(EXAMPLES / name))
    assert proc.returncode == 0
    assert proc.stderr == ""
    assert proc.stdout == ""


@pytest.mark.parametrize("name", ["shape_mismatch.oc", "wrong_argument.oc"])
def test_every_example_with_a_mistake_reports_it(compiler, name):
    proc = run(compiler, "-v", str(EXAMPLES / name))
    assert proc.returncode == 1
    assert proc.stderr.count(": error: ") == 1
    assert proc.stderr.count(": warning: ") == 0


def test_dump_flags_cannot_be_combined(compiler, source):
    proc = run(compiler, "-fdump-tokens", "-fdump-ir", str(source))
    assert proc.returncode == 2
    assert "can be given" in proc.stderr


def test_the_ir_is_dumped_with_fdump_ir(compiler, tmp_path):
    path = write(tmp_path, "function main() -> i32 {\n    return 1;\n}\n")
    proc = run(compiler, "-fdump-ir", str(path))
    assert proc.returncode == 0
    assert proc.stderr == ""
    assert proc.stdout.startswith("function main() -> i32")
    assert "ret" in proc.stdout


def test_a_dump_of_the_ir_goes_to_the_file_given_with_o(compiler, tmp_path):
    path = write(tmp_path, "function main() -> i32 {\n    return 1;\n}\n")
    proc = run(compiler, "-fdump-ir", "-o", str(tmp_path / "ir.txt"), str(path))
    assert proc.returncode == 0
    assert proc.stdout == ""
    assert "function main" in (tmp_path / "ir.txt").read_text(encoding="utf-8")


def test_no_ir_is_dumped_when_the_program_has_an_error(compiler, tmp_path):
    path = write(tmp_path, "function main() -> i32 {\n    i32 a = b;\n    return 0;\n}\n")
    proc = run(compiler, "-fdump-ir", str(path))
    assert proc.returncode == 1
    assert proc.stdout == ""
    assert "undeclared identifier" in proc.stderr
