from dataclasses import dataclass
import math
import os
from pathlib import Path

TX_UUID = '0000ae01-0000-1000-8000-00805f9b34fb'
RX_UUID = '0000ae02-0000-1000-8000-00805f9b34fb'
SERVICE_UUID = '0000ae30-0000-1000-8000-00805f9b34fb'
DEFAULT_ADDRESS = os.environ.get('AGENDAPRINT_PRINTER_ADDRESS', '').strip().upper()
DATA_DIR = Path(os.environ.get('LOCALAPPDATA', str(Path.home()))) / 'AgendaPrint'


@dataclass(frozen=True)
class Pacing:
    chunk_size: int = 20
    chunk_delay_ms: float = 5
    row_delay_ms: float = 0
    end_feed_steps: int = 96

    def __post_init__(self):
        if not isinstance(self.chunk_size, int) or not 1 <= self.chunk_size <= 512:
            raise ValueError('Chunk BLE: 1..512 byte')
        if not isinstance(self.end_feed_steps, int) or not 0 <= self.end_feed_steps <= 65535:
            raise ValueError('Avanzamento finale: 0..65535 passi (0 disabilita)')
        for value in (self.chunk_delay_ms, self.row_delay_ms):
            if not math.isfinite(value) or not 0 <= value <= 5000:
                raise ValueError('Pacing: 0..5000 ms, valore finito')
