"""Launch GUI, or run a read-only BLE inventory with --scan."""
import argparse
import asyncio
import json
import sys


def main():
    parser=argparse.ArgumentParser(description='AgendaPrint v0.1 • diagnostica MX10')
    parser.add_argument('--scan',action='store_true',help='Scansione BLE, JSON su stdout; nessuna connessione')
    parser.add_argument('--smoke-test',action='store_true',help='Apri GUI, renderizza e chiudi per verifica locale')
    args=parser.parse_args()
    if sys.version_info < (3,10): parser.error('Richiesto Python 3.10 o successivo')
    if args.scan:
        from agendaprint.ble import PrinterDriver
        async def scan():
            driver=PrinterDriver(lambda *e:None)
            result=await driver.scan()
            return [{'name':d.name,'address':d.address,'rssi':a.rssi,'services':a.service_uuids} for d,a in result]
        try:
            print(json.dumps(asyncio.run(scan()),ensure_ascii=False,indent=2))
        except Exception as exc:
            print(json.dumps({'error':str(exc),'type':type(exc).__name__},ensure_ascii=False))
            return 1
    else:
        from agendaprint.gui import launch
        launch(smoke_test=args.smoke_test)
    return 0


if __name__=='__main__':
    raise SystemExit(main())
