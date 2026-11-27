"""Compile the actual portable receipt renderer, without BLE or a printer."""
import pathlib
import shutil
import subprocess
import pytest
ROOT = pathlib.Path(__file__).resolve().parents[1]
def test_receipt_renderer(tmp_path):
    compiler = shutil.which("g++")
    if not compiler:
        pytest.skip("Native g++ unavailable")
    executable = tmp_path / "receipt-tests.exe"
    result = subprocess.run([compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror",
        "-I", str(ROOT / "firmware/src"), str(ROOT / "firmware/test/receipt_test.cpp"),
        str(ROOT / "firmware/src/core.cpp"), str(ROOT / "firmware/src/receipt.cpp"),
        str(ROOT / "firmware/src/receipt_text.cpp"),
        "-o", str(executable)], capture_output=True, text=True)
    assert result.returncode == 0, result.stderr
    result = subprocess.run([str(executable)], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
