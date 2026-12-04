"""
Run the compiler with -fdump-ir on every tests/ir/cases/<area>/<name>.oc and compare the IR it
prints with tests/ir/expected/<area>/<name>.ir.

A case is a valid program with no diagnostics, so the compiler should exit with 0 and print
nothing to stderr. The area groups the cases by what they build, such as scalars, control, arrays
or functions. The first line of a case is a comment that says what the program does.
"""

import difflib
import subprocess
from pathlib import Path

import pytest

IR_DIR = Path(__file__).resolve().parent
CASES_DIR = IR_DIR / "cases"
EXPECTED_DIR = IR_DIR / "expected"
CASES = sorted(CASES_DIR.rglob("*.oc"))
IDS = [str(p.relative_to(CASES_DIR).with_suffix("")) for p in CASES]


@pytest.mark.parametrize("case", CASES, ids=IDS)
def test_ir(case, compiler):
    relative = case.relative_to(CASES_DIR)
    expected_file = EXPECTED_DIR / relative.with_suffix(".ir")

    proc = subprocess.run(
        [str(compiler), "-fdump-ir", case.name],
        cwd=case.parent,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    problems = []
    if proc.returncode != 0:
        problems.append(f"exit status: expected 0, exited with {proc.returncode}")
    if proc.stderr:
        problems.append(f"expected no diagnostics, got:\n{proc.stderr}")
    expected = expected_file.read_text(encoding="utf-8").splitlines()
    actual = proc.stdout.splitlines()
    if actual != expected:
        diff = difflib.unified_diff(expected, actual, "expected", "actual", lineterm="")
        problems.append(f"{expected_file.name} differs:\n" + "\n".join(diff))
    if problems:
        pytest.fail("\n".join(problems), pytrace=False)


def test_every_case_has_an_expected_file_and_the_other_way_round():
    cases = {p.relative_to(CASES_DIR).with_suffix("") for p in CASES}
    expected = {p.relative_to(EXPECTED_DIR).with_suffix("") for p in EXPECTED_DIR.rglob("*.ir")}
    assert cases == expected
