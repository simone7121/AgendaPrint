import pathlib,shutil,subprocess
import pytest
ROOT=pathlib.Path(__file__).resolve().parents[1]
def test_device_settings_and_network(tmp_path):
    compiler=shutil.which('g++')
    if not compiler:pytest.skip('Native g++ required')
    cjson=ROOT/'.pio-home/packages/framework-espidf/components/json/cJSON'
    target=tmp_path/'settings.exe'
    result=subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-I',str(ROOT/'firmware/src'),'-I',str(cjson),str(ROOT/'firmware/test/settings_test.cpp'),str(ROOT/'firmware/src/device_settings.cpp'),str(cjson/'cJSON.c'),'-o',str(target)],capture_output=True,text=True)
    assert result.returncode==0,result.stderr
    result=subprocess.run([str(target)],capture_output=True,text=True)
    assert result.returncode==0,result.stdout+result.stderr
