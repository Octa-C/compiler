"""
Run the C++ unit tests of tests/unit, one pytest test for each of them.

The unit tests are built into unit_tests, next to the compiler, by `make test`. Each test runs in
a directory of its own, so the files it writes do not stay in the repository.
"""

import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
BINARY_NAME = "unit_tests.exe" if sys.platform == "win32" else "unit_tests"
MISSING = "unit_tests_are_not_built"


def unit_binary(config):
    """
    Return the path of unit_tests, which is in the directory of the compiler.
    """
    arg = config.getoption("--compiler")
    default = ROOT / "build" / "octacc"
    compiler = Path(arg).resolve() if arg else default
    return compiler.parent / BINARY_NAME


def pytest_generate_tests(metafunc):
    if "unit_test" not in metafunc.fixturenames:
        return
    binary = unit_binary(metafunc.config)
    names = []
    if binary.exists():
        listing = subprocess.run([str(binary), "--list"], capture_output=True, text=True)
        names = listing.stdout.split()
    metafunc.parametrize("unit_test", names or [MISSING])


def test_unit(unit_test, request, tmp_path):
    binary = unit_binary(request.config)
    if unit_test == MISSING:
        pytest.fail(f"{binary} not found. Run `make test`, which builds it.", pytrace=False)
    proc = subprocess.run([str(binary), unit_test], capture_output=True, text=True, cwd=tmp_path)
    assert proc.returncode == 0, proc.stderr
