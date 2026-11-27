import pathlib, shutil, subprocess
import pytest
ROOT=pathlib.Path(__file__).resolve().parents[1]
def test_persistent_spool_and_event_observer(tmp_path):
    compiler=shutil.which('g++')
    cjson=ROOT/'.pio-home/packages/framework-espidf/components/json/cJSON'
    if not compiler or not (cjson/'cJSON.c').exists(): pytest.skip('Requires native g++ and ESP-IDF cJSON')
    exe=tmp_path/'spool-test.exe'
    result=subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-DAGENDAPRINT_HOST','-I',str(ROOT/'firmware/src'),'-I',str(cjson),str(ROOT/'firmware/test/spool_test.cpp'),str(ROOT/'firmware/src/spool.cpp'),str(ROOT/'firmware/src/observer.cpp'),str(ROOT/'firmware/src/delivery_finalizer.cpp'),str(cjson/'cJSON.c'),'-o',str(exe)],capture_output=True,text=True,timeout=40)
    assert result.returncode==0,result.stderr
    (tmp_path/'store').mkdir()
    (tmp_path/'store-corrupt').mkdir()
    (tmp_path/'store-recovery').mkdir()
    (tmp_path/'store-retained').mkdir()
    (tmp_path/'store-finalizer').mkdir()
    result=subprocess.run([str(exe),str(tmp_path/'store')],capture_output=True,text=True,timeout=10)
    assert result.returncode==0,result.stdout+result.stderr
