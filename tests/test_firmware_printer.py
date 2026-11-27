"""Actual printer transport with locally authored fake OS/BLE boundaries; no device."""
import pathlib
import shutil
import subprocess

import pytest

ROOT = pathlib.Path(__file__).resolve().parents[1]


@pytest.fixture(scope="module")
def printer_harness(tmp_path_factory):
    compiler = shutil.which("g++")
    if not compiler:
        pytest.skip("Native printer harness requires g++")
    executable = tmp_path_factory.mktemp("printer") / "printer-tests.exe"
    result = subprocess.run([
        compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror",
        '-DAGENDAPRINT_PRINTER_ADDRESS="02:00:00:00:00:01"',
        "-I", str(ROOT / "firmware/test/printer_stubs"),
        "-I", str(ROOT / "firmware/src"),
        str(ROOT / "firmware/test/printer_test.cpp"),
        str(ROOT / "firmware/src/printer.cpp"),
        str(ROOT / "firmware/src/core.cpp"), "-o", str(executable),
    ], capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, result.stdout + result.stderr
    return executable


@pytest.mark.parametrize("address",['02:00:00:00:00:01',''])
def test_configurable_printer_target(tmp_path,address):
    compiler=shutil.which("g++")
    if not compiler:
        pytest.skip("Native printer harness requires g++")
    executable=tmp_path/"target.exe"
    result=subprocess.run([compiler,"-std=c++17","-Wall","-Wextra","-Werror",
        f'-DAGENDAPRINT_PRINTER_ADDRESS="{address}"',
        "-I",str(ROOT/"firmware/src"),str(ROOT/"firmware/test/printer_target_test.cpp"),
        "-o",str(executable)],capture_output=True,text=True)
    assert result.returncode==0,result.stderr
    subprocess.run([str(executable)],check=True)


@pytest.mark.parametrize("scenario", ["cancel_before", "cancel_frame", "success", "write_failure","raster_options"])
def test_printer_transport(printer_harness, scenario):
    result = subprocess.run([str(printer_harness), scenario], capture_output=True,
                            text=True, timeout=5)
    assert result.returncode == 0, result.stdout + result.stderr
