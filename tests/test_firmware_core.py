"""Compile and execute actual portable C++ code against independent fixtures."""
import pathlib
import shutil
import subprocess
import os
import pytest

ROOT=pathlib.Path(__file__).resolve().parents[1]

def test_portable_firmware_protocol_and_agenda(tmp_path):
    compiler=shutil.which('g++')
    if not compiler: pytest.skip('Native g++ compiler unavailable; firmware cross build still required')
    executable=tmp_path/'firmware-tests.exe'
    result=subprocess.run([compiler,'-std=c++11','-Wall','-Wextra','-Werror',
        '-I',str(ROOT/'firmware/src'),str(ROOT/'firmware/test/core_test.cpp'),
        str(ROOT/'firmware/src/core.cpp'),'-o',str(executable)],capture_output=True,text=True)
    assert result.returncode==0,result.stderr
    result=subprocess.run([str(executable)],capture_output=True,text=True)
    assert result.returncode==0,result.stdout+result.stderr

def test_calendar_https_contract(tmp_path):
    compiler=shutil.which('g++')
    local=ROOT/'.pio-home'
    package=pathlib.Path(os.environ.get('PLATFORMIO_CORE_DIR',str(local if local.exists() else pathlib.Path.home()/'.platformio')))
    cjson=package/'packages/framework-espidf/components/json/cJSON'
    if not compiler or not (cjson/'cJSON.c').exists():
        pytest.skip('Calendar host harness requires native g++ and installed ESP-IDF cJSON')
    executable=tmp_path/'calendar-tests.exe'
    result=subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror',
        '-I',str(ROOT/'firmware/test/calendar_stubs'),'-I',str(cjson),
        str(ROOT/'firmware/test/calendar_test.cpp'),str(ROOT/'firmware/src/core.cpp'),
        str(cjson/'cJSON.c'),'-o',str(executable)],capture_output=True,text=True)
    assert result.returncode==0,result.stderr
    result=subprocess.run([str(executable)],capture_output=True,text=True)
    assert result.returncode==0,result.stdout+result.stderr
