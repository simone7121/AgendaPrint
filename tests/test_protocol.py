import pytest
from agendaprint.protocol import Frame, StreamDecoder, crc8, command, feed, raster_line, describe

CAPTURES = [
    '51 78 A3 00 01 00 00 00 FF',
    '51 78 A3 01 03 00 00 00 31 97 FF',
    '51 78 A8 00 01 00 00 00 FF',
    '51 78 A8 01 0A 00 51 00 00 31 2E 30 2E 31 31 00 A9 FF',
    '51 78 A1 00 02 00 30 00 F9 FF',
    '51 78 AE 01 01 00 00 00 FF',
]

@pytest.mark.parametrize('hexdata', CAPTURES)
def test_capture_crc_and_roundtrip(hexdata):
    raw = bytes.fromhex(hexdata)
    assert crc8(raw[6:-2]) == raw[-2]
    f = Frame.decode(raw)
    assert f.encode() == raw

def test_known_commands():
    assert command(0xA3) == bytes.fromhex(CAPTURES[0])
    assert feed(48) == bytes.fromhex(CAPTURES[4])
    assert len(raster_line(bytes(48))) == 56
    with pytest.raises(ValueError): raster_line(bytes(47))
    with pytest.raises(ValueError): feed(-1)
    with pytest.raises(ValueError): feed(65536)

@pytest.mark.parametrize('change', [0, 3, 4, 7, 8])
def test_reject_corruption(change):
    raw = bytearray.fromhex(CAPTURES[0]); raw[change] ^= 0x40
    with pytest.raises(ValueError): Frame.decode(raw)

def test_stream_fragment_coalesce_and_resync():
    raw = bytes.fromhex(CAPTURES[1]); decoder = StreamDecoder()
    assert decoder.feed(b'noise'+raw[:4]) == []
    assert decoder.feed(raw[4:]+raw) == [Frame.decode(raw)]*2
    bad = bytearray(raw); bad[-2] ^= 1
    assert decoder.feed(bytes(bad)+raw) == [Frame.decode(raw)]
    assert decoder.errors

def test_stream_bounded_and_invalid_length_resync():
    decoder = StreamDecoder()
    raw = bytes.fromhex(CAPTURES[1])
    assert decoder.feed(b'\x51\x78\xa3\x01\xff\xff'+raw) == [Frame.decode(raw)]
    decoder.feed(b'x'*100000)
    assert len(decoder.buffer) <= 1

def test_semantics_do_not_claim_battery_or_ack():
    assert '1.0.11' in describe(Frame.decode(bytes.fromhex(CAPTURES[3])))
    assert '%' not in describe(Frame.decode(bytes.fromhex(CAPTURES[1])))
    assert 'non verificata' in describe(Frame.decode(bytes.fromhex(CAPTURES[5])))
