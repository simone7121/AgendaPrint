"""Pure Cat Printer framing. No BLE or GUI dependencies."""
from dataclasses import dataclass
import re


def crc8(payload: bytes) -> int:
    """CRC-8/SMBUS parameters: poly 07, init/xorout 00, non-reflected."""
    crc = 0
    for value in payload:
        crc ^= value
        for _ in range(8):
            crc = ((crc << 1) ^ (0x07 if crc & 0x80 else 0)) & 0xFF
    return crc


@dataclass(frozen=True)
class Frame:
    opcode: int
    direction: int
    payload: bytes

    def encode(self) -> bytes:
        if not 0 <= self.opcode <= 255 or self.direction not in (0, 1):
            raise ValueError('Opcode o direzione non validi')
        if len(self.payload) > 65535:
            raise ValueError('Payload troppo lungo')
        return (b'\x51\x78' + bytes((self.opcode, self.direction))
                + len(self.payload).to_bytes(2, 'little') + self.payload
                + bytes((crc8(self.payload), 255)))

    @classmethod
    def decode(cls, raw: bytes):
        if len(raw) < 8 or raw[:2] != b'\x51\x78' or raw[-1] != 255:
            raise ValueError('Header, terminatore o dimensione non validi')
        if raw[3] not in (0, 1) or len(raw) != int.from_bytes(raw[4:6], 'little') + 8:
            raise ValueError('Direzione o lunghezza non valida')
        if crc8(raw[6:-2]) != raw[-2]:
            raise ValueError('CRC non valido')
        return cls(raw[2], raw[3], bytes(raw[6:-2]))


def command(opcode: int, payload: bytes = b'\0') -> bytes:
    return Frame(opcode, 0, payload).encode()


def feed(steps: int = 48) -> bytes:
    if not 0 <= steps <= 65535:
        raise ValueError('Passi carta: 0..65535')
    return command(0xA1, steps.to_bytes(2, 'little'))


def raster_line(row: bytes) -> bytes:
    if len(row) != 48:
        raise ValueError('Una riga raster deve contenere 48 byte')
    return command(0xA2, row)


def describe(frame: Frame) -> str:
    if frame.opcode == 0xA8 and frame.direction == 1:
        match = re.search(rb'\d+\.\d+\.\d+', frame.payload)
        return 'Firmware: ' + (match[0].decode('ascii') if match else 'non riconosciuto')
    if frame.opcode == 0xA3:
        return 'Stato grezzo: ' + frame.payload.hex(' ').upper() + ' (campi da verificare)'
    if frame.opcode == 0xAE:
        return 'Notifica AE: ' + frame.payload.hex(' ').upper() + ' (semantica non verificata)'
    return f'Opcode {frame.opcode:02X}, dir={frame.direction}: {frame.payload.hex(" ").upper()}'


class StreamDecoder:
    """Reassembles notifications; discards noise and corrupt frames.

    Diagnostic RX payload limit 1024 is intentional; it is not a wire-format limit.
    """
    def __init__(self):
        self.buffer = bytearray()
        self.errors = 0

    def feed(self, data: bytes) -> list[Frame]:
        self.buffer.extend(data)
        result = []
        while self.buffer:
            index = self.buffer.find(b'\x51\x78')
            if index < 0:
                self.buffer[:] = b'\x51' if self.buffer[-1:] == b'\x51' else b''
                break
            del self.buffer[:index]
            if len(self.buffer) < 6:
                break
            size = int.from_bytes(self.buffer[4:6], 'little') + 8
            if size > 1032 or self.buffer[3] not in (0, 1):
                del self.buffer[0]; self.errors += 1
                continue
            if len(self.buffer) < size:
                break
            try:
                frame = Frame.decode(bytes(self.buffer[:size]))
            except ValueError:
                del self.buffer[0]; self.errors += 1
            else:
                result.append(frame)
                del self.buffer[:size]
        return result
