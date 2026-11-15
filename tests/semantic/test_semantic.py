"""
Run the compiler on every tests/semantic/cases/<name>.oc and compare with tests/semantic/expected/.

Each case is one test. It checks the diagnostics on stderr against <name>.stderr (none expected
if that file is absent) and the exit code, which should be 1 when an error is expected and 0
otherwise, because a program with only warnings still compiles.
"""

import difflib
import subprocess
from pathlib import Path

import pytest

SEMANTIC_DIR = Path(__file__).resolve().parent
CASES_DIR = SEMANTIC_DIR / "cases"
EXPECTED_DIR = SEMANTIC_DIR / "expected"
CASES = sorted(CASES_DIR.glob("*.oc"))


def read_lines(path):
    return path.read_text(encoding="utf-8").splitlines() if path.exists() else []


@pytest.mark.parametrize("case", CASES, ids=[p.stem for p in CASES])
def test_semantic(case, compiler):
    stderr_file = EXPECTED_DIR / f"{case.stem}.stderr"
    expected = read_lines(stderr_file)

    proc = subprocess.run(
        [str(compiler), case.name],
        cwd=case.parent,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
    )
    problems = []
    want_code = 1 if any(": error: " in line for line in expected) else 0
    if proc.returncode != want_code:
        problems.append(f"exit status: expected {want_code}, exited with {proc.returncode}")
    if proc.stdout:
        problems.append(f"expected no output on stdout, got:\n{proc.stdout}")
    actual = proc.stderr.splitlines()
    if actual != expected:
        diff = difflib.unified_diff(expected, actual, "expected", "actual", lineterm="")
        problems.append(f"{stderr_file.name} differs:\n" + "\n".join(diff))
    if problems:
        pytest.fail("\n".join(problems), pytrace=False)
