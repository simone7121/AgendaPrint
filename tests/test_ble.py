import asyncio
import pytest
from agendaprint.ble import PrinterDriver
from agendaprint.config import Pacing, TX_UUID, RX_UUID
from agendaprint.protocol import command, Frame, feed

class Characteristic:
    def __init__(self, uuid, properties):
        self.uuid, self.properties = uuid, properties
        self.max_write_without_response_size = 20

class Services:
    def get_characteristic(self, uuid):
        return Characteristic(uuid, ['write-without-response'] if uuid == TX_UUID else ['notify'])

class FakeClient:
    def __init__(self, target, disconnected_callback):
        self.is_connected = False
        self.services = Services()
        self.callback = disconnected_callback
        self.writes = []
        self.on_write = None
    async def connect(self): self.is_connected = True
    async def start_notify(self, uuid, callback):
        assert uuid == RX_UUID
        self.notify = callback
    async def disconnect(self):
        self.is_connected = False
        self.callback(self)
    async def write_gatt_char(self, characteristic, data, response):
        assert characteristic.uuid == TX_UUID and response is False
        self.writes.append(bytes(data))
        if self.on_write: self.on_write()

def test_chunks_and_print_progress_only_after_whole_row():
    async def run():
        events=[]; driver=PrinterDriver(lambda *e: events.append(e), client_factory=FakeClient)
        await driver.connect('test')
        await driver.print_rows([bytes(48)]*2, Pacing(20, 0, 0, end_feed_steps=0))
        assert list(map(len,driver.client.writes)) == [20,20,16]*2
        assert b''.join(driver.client.writes) == command(0xA2,bytes(48))*2
        assert [e[1] for e in events if e[0]=='progress'] == [(1,2),(2,2)]
        await driver.disconnect()
        assert not driver.connected
    asyncio.run(run())

def test_cancel_finishes_current_frame_then_stops():
    async def run():
        driver=PrinterDriver(lambda *e: None, client_factory=FakeClient)
        await driver.connect('test')
        driver.client.on_write = driver.cancel_print
        with pytest.raises(asyncio.CancelledError):
            await driver.print_rows([bytes(48)]*2, Pacing(20,0,0))
        assert b''.join(driver.client.writes) == command(0xA2,bytes(48))
    asyncio.run(run())

def test_query_reassembles_notification_and_timeout():
    async def run():
        events=[]; driver=PrinterDriver(lambda *e: events.append(e), client_factory=FakeClient)
        await driver.connect('test')
        raw=Frame(0xA8,1,b'Q\0\0' + b'1.0.11\0').encode()
        def response():
            driver.client.notify(None,raw[:5]); driver.client.notify(None,raw[5:])
        driver.client.on_write=response
        result=await driver.query(0xA8,Pacing(20,0,0),timeout=.1)
        assert result.payload.endswith(b'1.0.11\0')
        driver.client.on_write=None
        with pytest.raises(TimeoutError): await driver.query(0xA3,Pacing(20,0,0),timeout=.01)
        assert not driver.pending
    asyncio.run(run())

def test_invalid_job_sends_nothing_and_busy_operations_rejected():
    async def run():
        driver=PrinterDriver(lambda *e: None, client_factory=FakeClient)
        await driver.connect('test')
        with pytest.raises(ValueError): await driver.print_rows([bytes(48),bytes(47)],Pacing())
        assert driver.client.writes == []
        async with driver.lock:
            with pytest.raises(RuntimeError): await driver.send(command(0xA3),Pacing())
    asyncio.run(run())

def test_notify_failure_cleans_up():
    class Broken(FakeClient):
        async def start_notify(self,*args): raise OSError('notify failed')
    async def run():
        driver=PrinterDriver(lambda *e: None, client_factory=Broken)
        with pytest.raises(OSError): await driver.connect('test')
        assert driver.client is None and not driver.connected
    asyncio.run(run())

def test_pacing_validation():
    for args in [(0,0,0),(513,0,0),(20,-1,0),(20,0,float('nan'))]:
        with pytest.raises(ValueError): Pacing(*args)

def test_default_pacing_is_faster_with_extra_paper():
    pacing=Pacing()
    assert pacing.chunk_size == 20
    assert pacing.chunk_delay_ms == 5
    assert pacing.row_delay_ms == 0
    assert pacing.end_feed_steps == 96
    with pytest.raises(ValueError): Pacing(end_feed_steps=-1)

def test_feed_only_after_successful_print():
    async def run():
        driver=PrinterDriver(lambda *e:None,client_factory=FakeClient)
        await driver.connect('test')
        await driver.print_rows([bytes(48)],Pacing(20,0,0,end_feed_steps=96))
        assert b''.join(driver.client.writes) == command(0xA2,bytes(48))+feed(96)
    asyncio.run(run())

def test_write_failure_disconnects_to_avoid_partial_frame_reuse():
    class Broken(FakeClient):
        async def write_gatt_char(self, *args, **kwargs):
            raise OSError('write failed; acceptance unknown')
    async def run():
        driver=PrinterDriver(lambda *e:None,client_factory=Broken)
        await driver.connect('test')
        with pytest.raises(OSError): await driver.print_rows([bytes(48)],Pacing(20,0,0))
        assert not driver.connected
        with pytest.raises(ConnectionError): await driver.send(command(0xA3),Pacing())
    asyncio.run(run())

def test_disconnect_during_pending_query_unblocks_waiter():
    async def run():
        driver=PrinterDriver(lambda *e:None,client_factory=FakeClient)
        await driver.connect('test')
        driver.client.on_write=lambda:driver._disconnected(driver.client)
        with pytest.raises(ConnectionError): await driver.query(0xA3,Pacing(20,0,0),timeout=1)
        assert not driver.pending
    asyncio.run(run())

def test_cancel_during_raster_preparation_sends_nothing():
    async def run():
        driver=PrinterDriver(lambda *e:None,client_factory=FakeClient)
        await driver.connect('test')
        def slow_rows():
            driver.cancel_print()
            yield bytes(48)
        with pytest.raises(asyncio.CancelledError):
            await driver.print_rows(slow_rows(),Pacing(20,0,0))
        assert not driver.client.writes
    asyncio.run(run())

def test_new_query_discards_stale_truncated_rx():
    async def run():
        driver=PrinterDriver(lambda *e:None,client_factory=FakeClient)
        await driver.connect('test')
        driver._notification(None,b'\x51\x78\xa3\x01\x80\0\0')
        driver.client.on_write=lambda:driver.client.notify(None,Frame(0xA3,1,b'\0\0\x31').encode())
        result=await driver.query(0xA3,Pacing(20,0,0),timeout=.02)
        assert result.payload==b'\0\0\x31'
    asyncio.run(run())

def test_task_cancellation_during_pacing_disconnects_partial_frame():
    async def run():
        written=asyncio.Event()
        driver=PrinterDriver(lambda kind,value: written.set() if kind=='hex' else None,client_factory=FakeClient)
        await driver.connect('test')
        client=driver.client
        task=asyncio.create_task(driver.print_rows([bytes(48)],Pacing(20,1000,0)))
        await asyncio.wait_for(written.wait(),1)
        task.cancel()
        with pytest.raises(asyncio.CancelledError): await task
        assert not driver.connected
        assert not client.is_connected
        assert list(map(len,client.writes))==[20]
    asyncio.run(run())
