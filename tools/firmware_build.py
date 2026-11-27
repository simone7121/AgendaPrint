"""Build/upload through PlatformIO, accommodating spaces in Windows user names."""
import argparse
import ctypes
import os
from pathlib import Path
import subprocess
import sys

def main():
    parser=argparse.ArgumentParser(description='Compila AgendaPrint ESP32-C6')
    parser.add_argument('--upload',metavar='COM',help='Compila e carica sulla porta indicata')
    args=parser.parse_args()
    root=Path(__file__).resolve().parents[1]
    env=os.environ.copy()
    core=env.get('PLATFORMIO_CORE_DIR',str(root/'.pio-home'))
    env['PLATFORMIO_CORE_DIR']=core
    if os.name=='nt' and ' ' in core:
        short=ctypes.create_unicode_buffer(32768)
        if ctypes.windll.kernel32.GetShortPathNameW(core,short,len(short)):
            env['PLATFORMIO_CORE_DIR']=short.value
        else:
            parser.error('PlatformIO richiede un percorso toolchain senza spazi; impostare PLATFORMIO_CORE_DIR.')
    command=[sys.executable,'-m','platformio','run','-d',str(root/'firmware')]
    if args.upload: command+=['-t','upload','--upload-port',args.upload]
    return subprocess.call(command,cwd=root,env=env)

if __name__=='__main__':
    raise SystemExit(main())
