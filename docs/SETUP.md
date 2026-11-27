# Installare AgendaPrint sulla ESP32-C6

Firmware corrente: **0.4.2**. Target verificato: ESP32-C6-DevKitC-1, flash 8 MB.
Usa ESP-IDF 5.5, NimBLE e PlatformIO espressif32 6.12.0.

## 1. Prepara il PC

Dalla cartella del progetto, con Python 3.10+ e Tkinter installati:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt -r requirements-firmware.txt
```

## 2. Scegli la stampante

Trova il MAC con una scansione usando lo [strumento desktop](DESKTOP.md).

Il MAC della stampante è una configurazione locale, non un valore condiviso dal progetto.

```powershell
Copy-Item firmware/src/printer_config.example.h firmware/src/printer_config.local.h
```

Modifica la riga nel file copiato, usando il MAC rilevato con una scansione BLE:

```cpp
#define AGENDAPRINT_PRINTER_ADDRESS "AA:BB:CC:DD:EE:FF"
```

L’indirizzo mostrato è un esempio. Senza una configurazione valida il firmware non
si collega a nessuna stampante. `printer_config.local.h` è escluso da Git e dagli
archivi pubblici. Non cambiare il file di esempio per memorizzare il tuo indirizzo.

## 3. Compila e carica

Dalla radice del progetto:

```powershell
.\.venv\Scripts\python.exe -m tools.firmware_build
.\.venv\Scripts\python.exe -m tools.firmware_build --upload COM4
```

Sostituisci `COM4` con la porta della scheda. Puoi elencare le porte con:

```powershell
.\.venv\Scripts\python.exe -m serial.tools.list_ports -v
```

Il wrapper scarica la toolchain in `.pio-home/`, evitando problemi con percorsi
Windows contenenti spazi. Chiudi monitor seriali e altre applicazioni che occupano
la porta prima del caricamento. Il primo download può richiedere alcuni minuti.

La tabella partizioni mantiene NVS a `0x9000` e app a `0x10000`; la coda SPIFFS usa
`0x310000`, dimensione 2 MB. Prima di sostituire un firmware esistente, conserva
un backup privato della flash. Non pubblicare backup o immagini di dispositivi già
configurati: possono contenere credenziali. Una partizione coda non vuota e non
riconoscibile produce un errore, anziché essere formattata automaticamente.

## 4. Collega Google e Wi-Fi

Segui [guida Google Calendar](GOOGLE_SETUP.md), poi apri **Configura ESP32.cmd**.
Il programma richiede porta USB, client OAuth Desktop e Wi-Fi 2,4 GHz. Dopo il
consenso trasferisce la configurazione alla scheda e la riavvia.

## 5. Apri la dashboard

Apri **Apri Dashboard.cmd**. Il programma usa COM4; per una porta diversa:

```powershell
.\.venv\Scripts\python.exe -m tools.dashboard --port COM7
```

L’utente web è `admin`; la password casuale si recupera solo con accesso USB.
Non viene salvata su file dal launcher.

## Rete e recupero

La pagina permette di cambiare Wi-Fi, DHCP e IP statico. Il nome mDNS è
`agendaprint.local`; se il sistema non lo risolve, usa l’IP mostrato dal dispositivo.
Alla prima configurazione viene usato DHCP.

Dopo 60 secondi senza Wi-Fi compare la rete protetta **AgendaPrint-Recovery**:
password uguale a quella della dashboard, pagina `http://192.168.4.1/`.
Usala per correggere la rete. La configurazione Google resta separata dalle
impostazioni Wi-Fi.

## Coda e automatismi

I lavori accettati sono salvati come snapshot persistenti prima della risposta.
La coda FIFO contiene fino a 16 lavori da massimo 48 KB. Se la MX10 non è
raggiungibile, il lavoro resta in attesa; dopo un tentativo fallito riprova dopo
30 secondi, senza limite di tentativi. La pagina permette rimozione e riprova
immediata dei lavori in attesa.

L’agenda giornaliera usa orario e giorni configurati. Un avvio dopo l’orario può
recuperare il lavoro del giorno. La stampa dinamica rileva nuovi ID di eventi
previsti per oggi: attivazione, riattivazione e cambio di giorno creano una base
senza ristampare tutti gli eventi presenti. Limite: 256 ID al giorno.

Lavori già accodati conservano il contenuto originario. Se Calendar cambia dopo
l’accodamento, occorre una nuova stampa manuale. Errori o reset durante l’invio
possono ripetere righe: non c’è una garanzia di stampa fisica esattamente una volta.

## Limiti

| Risorsa | Limite |
| --- | --- |
| Eventi | 100 per giorno, 10 pagine API |
| Risposta Google | 48 KB per richiesta |
| Titolo / luogo / descrizione | 160 / 512 / 2048 byte UTF-8 |
| Dettagli complessivi | 24 KB per giorno |
| Scontrino | 16000 righe raster |

Luogo e descrizione troppo lunghi riportano `[TESTO ABBREVIATO]`. Il superamento
dei limiti di lavoro genera un errore esplicito. I caratteri non disponibili nel
font hanno un glifo sostitutivo. La vista calendario è volatile; gli snapshot in
coda sono persistenti. Non è disponibile l’aggiornamento OTA.

## Comandi USB

JSON UTF-8, una riga per richiesta, 115200 baud. Comandi: `status`, `configure`,
`web_access`, `probe`, `print_test`, `print`, `cancel`, `disconnect`.
Richieste fino a 8192 byte; risposte lette dal PC fino a 256 KB.

```powershell
.\.venv\Scripts\python.exe -m tools.device_setup --port COM4 --status
.\.venv\Scripts\python.exe -m tools.device_setup --port COM4 --print-test
.\.venv\Scripts\python.exe -m tools.device_setup --port COM4 --print
```

`print_test` usa due appuntamenti dimostrativi; `print` richiede l’agenda di oggi.
Un’accettazione conferma la coda, non la carta stampata. Le letture stato/firmware
via notifica non risultano funzionanti sul C6 verificato; la stampa non dipende da
quelle risposte. Vedi [hardware](HARDWARE.md) e [protocollo](PROTOCOL.md).
