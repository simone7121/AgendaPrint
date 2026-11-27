# Strumento desktop Windows

La GUI desktop permette scansione BLE, diagnostica e stampa diretta di testo e
immagini sulla MX10. È opzionale e non serve al funzionamento autonomo della C6.
È utile anche per trovare il MAC da impostare nel firmware.

## Avvio

Installa Python 3.10+ con Tkinter, crea `.venv` e installa `requirements.txt`.
Apri **Avvia AgendaPrint.cmd**, oppure:

```powershell
.\.venv\Scripts\python.exe main.py
```

## Uso

1. Accendi Bluetooth e stampante. Chiudi altre app che la tengono connessa.
2. Premi **Scansiona**, seleziona la MX10 e prendi nota del suo indirizzo.
3. Premi **Connetti / riconnetti**. Non è necessario fare pairing.
4. Prepara l’anteprima di testo o importa un’immagine, poi stampa l’anteprima.
5. Per annullare usa **Interrompi invio**: il frame in corso viene completato.

L’indirizzo iniziale è vuoto. Puoi precompilarlo tramite la variabile d’ambiente
`AGENDAPRINT_PRINTER_ADDRESS`; il valore non fa parte dei sorgenti pubblici.

Il raster è largo 384 pixel; immagini fino a 4096 righe, con soglia o dithering.
Il profilo iniziale usa chunk da 20 byte, pausa di 5 ms e feed finale di 96 passi.
Il feed avviene solo dopo un invio riuscito. Se la carta perde righe, aumenta le
pause; la lunghezza fisica del feed non è calibrata in millimetri.

## Diagnostica

```powershell
.\.venv\Scripts\python.exe main.py --scan
.\.venv\Scripts\python.exe main.py --smoke-test
```

I log ruotano in `%LOCALAPPDATA%/AgendaPrint/logs`. Possono contenere testo e raster
stampati: controllali prima di condividerli. Il pannello HEX accetta frame completi
con CRC e lunghezza validi; non applica configurazioni termiche automatiche.
