"""
Check that very large programs do not crash the compiler.

A program with a long list of statements or terms is valid and should compile. A program that
nests statements or expressions too deeply should get one error and no crash.
"""

import subprocess


def compile_source(compiler, tmp_path, source):
    path = tmp_path / "big.oc"
    path.write_text(source, encoding="utf-8")
    return subprocess.run(
        [str(compiler), path.name],
        cwd=tmp_path,
        capture_output=True,
        text=True,
        encoding="utf-8",
        errors="replace",
        timeout=120,
    )


def test_many_statements(compiler, tmp_path):
    body = "".join(f"    i32 v{i} = {i};\n" for i in range(100000))
    proc = compile_source(compiler, tmp_path, f"function main() -> i32 {{\n{body}    return 0;\n}}\n")
    assert proc.returncode == 0
    assert proc.stderr == ""


def test_many_terms_in_one_expression(compiler, tmp_path):
    terms = " + ".join(["1"] * 100000)
    proc = compile_source(
        compiler, tmp_path, f"function main() -> i32 {{\n    i64 a = {terms};\n    return 0;\n}}\n"
    )
    assert proc.returncode == 0


def test_many_array_elements(compiler, tmp_path):
    items = ", ".join(["1"] * 100000)
    proc = compile_source(
        compiler,
        tmp_path,
        f"function main() -> i32 {{\n    vector<i32> v = [{items}];\n    return 0;\n}}\n",
    )
    assert proc.returncode == 0


def test_many_functions(compiler, tmp_path):
    functions = "".join(f"function fn{i}() -> i32 {{\n    return {i};\n}}\n" for i in range(20000))
    proc = compile_source(
        compiler, tmp_path, functions + "function main() -> i32 {\n    return 0;\n}\n"
    )
    assert proc.returncode == 0


def test_deeply_nested_parentheses(compiler, tmp_path):
    depth = 20000
    source = f"function main() -> i32 {{\n    i32 a = {'(' * depth}1{')' * depth};\n    return 0;\n}}\n"
    proc = compile_source(compiler, tmp_path, source)
    assert proc.returncode == 1
    assert "nesting is too deep" in proc.stderr


def test_deeply_nested_statements(compiler, tmp_path):
    depth = 5000
    source = (
        "function main() -> i32 {\n"
        + "if (true) {\n" * depth
        + "}\n" * depth
        + "    return 0;\n}\n"
    )
    proc = compile_source(compiler, tmp_path, source)
    assert proc.returncode == 1
    assert "nesting is too deep" in proc.stderr


def test_long_chain_of_unary_operators(compiler, tmp_path):
    source = f"function main() -> i32 {{\n    i32 a = {'-' * 50000}1;\n    return 0;\n}}\n"
    proc = compile_source(compiler, tmp_path, source)
    assert proc.returncode == 1
    assert "nesting is too deep" in proc.stderr


def test_nesting_within_the_limit_is_accepted(compiler, tmp_path):
    depth = 200
    source = (
        "function main() -> i32 {\n"
        + "if (true) {\n" * depth
        + "}\n" * depth
        + f"    i32 a = {'(' * depth}1{')' * depth};\n    return 0;\n}}\n"
    )
    proc = compile_source(compiler, tmp_path, source)
    assert proc.returncode == 0
