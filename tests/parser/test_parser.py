"""
Run the compiler on every tests/parser/cases/<category>/<area>/<name>.oc and compare the
diagnostics with the expectations written in the program itself.

A case is a program, and its category says which diagnostics it has:

    none      no diagnostics
    syntax    syntax errors only
    semantic  semantic errors or warnings only
    both      syntax errors and semantic diagnostics

The area groups the cases by what they test, such as arrays, functions or control.

An expectation is a comment on the line where the diagnostic is reported:

    i32 a = 2;    // expect-error@9: redeclaration of 'a'

The text after the colon is the whole message, and the number after the @ is the column. The kind
is error, warning or note. A diagnostic that belongs to another line gives the offset to that line
before the column, as in expect-error@+1:1, which is how a diagnostic at the end of the input is
written. Several expectations can share a comment.

Each case is one test. It checks that the diagnostics printed to stderr are exactly the expected
ones, that nothing else is printed, the exit code, which should be 1 when an error is expected and 0
otherwise because a program with only warnings still compiles, and that the case is in the folder
of its category.

ACK: The test cases were written by Claude Sonnet 5.5

ACK: Writing the expected diagnostics as comments in the source is the approach of Clang's -verify
mode (the expected-error and expected-warning comments in the LLVM test suite) and of the dg-error
and dg-warning comments in GCC's DejaGnu tests. The syntax here is our own.
"""

import re
import subprocess
from collections import Counter
from pathlib import Path

import pytest

PARSER_DIR = Path(__file__).resolve().parent
CASES_DIR = PARSER_DIR / "cases"
CASES = sorted(CASES_DIR.rglob("*.oc"))
IDS = [str(p.relative_to(CASES_DIR).with_suffix("")) for p in CASES]

HEADER = re.compile(r"^\S+?:(\d+):(\d+): (error|warning|note): (.*)$")
EXCERPT = re.compile(r"^\s*\d+ \| |^\s*\| ")
EXPECTATION = re.compile(
    r"expect-(error|warning|note)@(?:([+-]\d+):)?(\d+): "
    r"(.*?)(?= expect-(?:error|warning|note)@|$)"
)
SYNTAX_MESSAGES = ("expected ", "nesting is too deep")


def expectations(text):
    """
    Return the diagnostics that the comments of a program expect, as (line, column, kind, message).
    """
    found = []
    for number, line in enumerate(text.splitlines(), start=1):
        comment = line.split("//", 1)[1] if "//" in line else ""
        for kind, offset, column, message in EXPECTATION.findall(comment):
            found.append((number + int(offset or 0), int(column), kind, message.strip()))
    return found


def category_of(diagnostics):
    """
    Return the category that a list of (line, column, kind, message) puts a program in.
    """
    messages = [d[3] for d in diagnostics if d[2] != "note"]
    if not messages:
        return "none"
    syntax = [m for m in messages if m.startswith(SYNTAX_MESSAGES)]
    if len(syntax) == len(messages):
        return "syntax"
    return "both" if syntax else "semantic"


def printed(stderr):
    """
    Return the diagnostics in the output as (line, column, kind, message), and the lines that are
    neither a diagnostic nor the source excerpt under one.
    """
    found = []
    stray = []
    for line in stderr.splitlines():
        header = HEADER.match(line)
        if header:
            number, column, kind, message = header.groups()
            found.append((int(number), int(column), kind, message))
        elif not EXCERPT.match(line):
            stray.append(line)
    return found, stray


def show(items):
    return "\n".join(f"  {line}:{column}: {kind}: {message}" for line, column, kind, message in items)


@pytest.mark.parametrize("case", CASES, ids=IDS)
def test_parser(case, compiler):
    relative = case.relative_to(CASES_DIR)
    expected = expectations(case.read_text(encoding="utf-8"))

    proc = subprocess.run(
        [str(compiler), case.name],
        cwd=case.parent,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    actual, stray = printed(proc.stderr)

    problems = []
    want_code = 1 if any(d[2] == "error" for d in expected) else 0
    if proc.returncode != want_code:
        problems.append(f"exit status: expected {want_code}, exited with {proc.returncode}")
    if proc.stdout:
        problems.append(f"expected no output on stdout, got:\n{proc.stdout}")
    if stray:
        problems.append("unexpected lines on stderr:\n" + "\n".join(f"  {s}" for s in stray))
    missing = Counter(expected) - Counter(actual)
    extra = Counter(actual) - Counter(expected)
    if missing:
        problems.append("expected but not reported:\n" + show(sorted(missing.elements())))
    if extra:
        problems.append("reported but not expected:\n" + show(sorted(extra.elements())))
    if category_of(expected) != relative.parts[0]:
        problems.append(
            f"the diagnostics make it a '{category_of(expected)}' case, "
            f"but it is in the '{relative.parts[0]}' folder"
        )
    if problems:
        pytest.fail("\n".join(problems), pytrace=False)
