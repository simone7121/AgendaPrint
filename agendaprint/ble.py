"""All BLE objects belong to the worker's asyncio loop. Never call Tk here."""
import asyncio
from contextlib import asynccontextmanager
import logging
import threading
from bleak import BleakClient, BleakScanner
from .config import Pacing, TX_UUID, RX_UUID
from .protocol import Frame, StreamDecoder, command, raster_line, feed

log = logging.getLogger('agendaprint')


class PrinterDriver:
    def __init__(self, emit, *, client_factory=BleakClient):
        self.emit = emit
        self.client_factory = client_factory
        self.client = None
        self.tx = None
        self.lock = asyncio.Lock()
        self.stop_print = threading.Event()
        self.decoder = StreamDecoder()
        self.pending = {}

    @property
    def connected(self):
        return self.client is not None and self.client.is_connected

    @asynccontextmanager
    async def operation(self):
        if self.lock.locked():
            raise RuntimeError('Operazione BLE già in corso')
        async with self.lock:
            yield

    async def scan(self, timeout=6):
        async with self.operation():
            devices = await BleakScanner.discover(timeout=timeout, return_adv=True)
            result = sorted(devices.values(), key=lambda pair: pair[1].rssi, reverse=True)
            self.emit('devices', result)
            return result

    def _disconnected(self, client):
        if client is not self.client:
            return
        self.tx = None
        self.decoder = StreamDecoder()
        self.stop_print.set()
        for future in self.pending.values():
            if not future.done(): future.set_exception(ConnectionError('Stampante disconnessa'))
        self.emit('connection', False)
        log.info('BLE disconnected')

    def _notification(self, sender, data):
        raw = bytes(data)
        self.emit('hex', ('RX', raw))
        log.debug('RX %s', raw.hex(' ').upper())
        errors = self.decoder.errors
        for frame in self.decoder.feed(raw):
            self.emit('frame', frame)
            future = self.pending.get(frame.opcode)
            if frame.direction == 1 and future is not None and not future.done():
                future.set_result(frame)
        if self.decoder.errors != errors:
            self.emit('message', 'RX scartato: frame corrotto o lunghezza non valida')

    async def connect(self, target):
        async with self.operation():
            if self.connected:
                raise RuntimeError('Disconnettere prima di cambiare dispositivo')
            self.decoder = StreamDecoder()
            client = self.client_factory(target, disconnected_callback=self._disconnected)
            self.client = client
            try:
                await asyncio.wait_for(client.connect(), 20)
                tx = client.services.get_characteristic(TX_UUID)
                rx = client.services.get_characteristic(RX_UUID)
                if tx is None or 'write-without-response' not in tx.properties:
                    raise RuntimeError('AE01 WRITE WITHOUT RESPONSE non disponibile')
                if rx is None or 'notify' not in rx.properties:
                    raise RuntimeError('AE02 NOTIFY non disponibile')
                self.tx = tx
                await asyncio.wait_for(client.start_notify(rx.uuid, self._notification), 10)
            except BaseException:
                try:
                    await asyncio.wait_for(client.disconnect(), 5)
                except Exception:
                    log.exception('Cleanup after connection failure')
                self.client = None; self.tx = None
                self.emit('connection', False)
                raise
            self.emit('connection', True)
            log.info('BLE connected: %s', getattr(target, 'address', target))

    async def disconnect(self):
        self.cancel_print()
        async with self.lock:
            client = self.client
            try:
                if client is not None:
                    await asyncio.wait_for(client.disconnect(), 8)
            finally:
                self.client = None; self.tx = None
                self.decoder = StreamDecoder()
                self.emit('connection', False)

    async def _write(self, raw: bytes, pacing: Pacing):
        if not self.connected or self.tx is None:
            raise ConnectionError('Stampante non connessa')
        limit = min(pacing.chunk_size, self.tx.max_write_without_response_size)
        if limit < 1:
            raise RuntimeError('Dimensione BLE negoziata non valida')
        try:
            for offset in range(0, len(raw), limit):
                if not self.connected:
                    raise ConnectionError('Connessione persa durante invio')
                chunk = raw[offset:offset + limit]
                await asyncio.wait_for(self.client.write_gatt_char(self.tx, chunk, response=False), 8)
                log.debug('TX %s', chunk.hex(' ').upper())
                self.emit('hex', ('TX', chunk))
                await asyncio.sleep(pacing.chunk_delay_ms / 1000)
        except (Exception, asyncio.CancelledError):
            # Includes task cancellation during pacing with a partial frame sent.
            try:
                if self.client is not None:
                    await asyncio.wait_for(self.client.disconnect(), 5)
            except Exception:
                log.exception('Disconnect after write failure')
            finally:
                self.client = None; self.tx = None
                self.emit('connection', False)
            raise

    async def send(self, raw: bytes, pacing: Pacing):
        if not raw or len(raw) > 65543:
            raise ValueError('Comando vuoto o troppo lungo')
        async with self.operation():
            await self._write(raw, pacing)

    async def query(self, opcode: int, pacing: Pacing, timeout=5):
        async with self.operation():
            # A previous incomplete unsolicited frame must not consume a new reply.
            self.decoder = StreamDecoder()
            future = asyncio.get_running_loop().create_future()
            self.pending[opcode] = future
            try:
                await self._write(command(opcode), pacing)
                try:
                    return await asyncio.wait_for(future, timeout)
                except asyncio.TimeoutError as exc:
                    self.decoder = StreamDecoder()
                    raise TimeoutError(f'Nessuna risposta a {opcode:02X} entro {timeout}s') from exc
            finally:
                self.pending.pop(opcode, None)
                if not future.done(): future.cancel()
                elif not future.cancelled(): future.exception()

    def cancel_print(self):
        self.stop_print.set()

    async def print_rows(self, data, pacing: Pacing):
        async with self.operation():
            self.stop_print.clear()
            # Lock and cancellation apply to preparation too, before any writes.
            data = await asyncio.to_thread(tuple, data)
            if not 1 <= len(data) <= 4096 or any(len(row) != 48 for row in data):
                raise ValueError('Raster: 1..4096 righe da 48 byte')
            for index, row in enumerate(data, 1):
                if self.stop_print.is_set():
                    raise asyncio.CancelledError('Stampa interrotta tra due frame')
                await self._write(raster_line(row), pacing)
                self.emit('progress', (index, len(data)))
                await asyncio.sleep(pacing.row_delay_ms / 1000)
            if self.stop_print.is_set():
                raise asyncio.CancelledError('Invio interrotto')
            if pacing.end_feed_steps:
                await self._write(feed(pacing.end_feed_steps), pacing)


class BleWorker:
    """Dedicated MTA thread for Windows WinRT, no Tk/COM imports on this thread."""
    def __init__(self, emit):
        self.emit = emit
        self.ready = threading.Event()
        self.thread = threading.Thread(target=self._run, daemon=True, name='AgendaPrint-BLE')
        self.thread.start()
        self.ready.wait(5)
        if not self.ready.is_set(): raise RuntimeError('Avvio worker BLE fallito')

    def _run(self):
        self.loop = asyncio.new_event_loop()
        asyncio.set_event_loop(self.loop)
        self.driver = PrinterDriver(self.emit)
        self.ready.set()
        try:
            self.loop.run_forever()
        finally:
            tasks = asyncio.all_tasks(self.loop)
            for task in tasks: task.cancel()
            self.loop.run_until_complete(asyncio.gather(*tasks, return_exceptions=True))
            try:
                self.loop.run_until_complete(self.driver.disconnect())
            except Exception:
                log.exception('Final worker disconnect failed')
            self.loop.run_until_complete(self.loop.shutdown_asyncgens())
            self.loop.run_until_complete(self.loop.shutdown_default_executor())
            self.loop.close()

    def submit(self, coroutine):
        return asyncio.run_coroutine_threadsafe(coroutine, self.loop)

    def stop(self):
        self.loop.call_soon_threadsafe(self.loop.stop)
