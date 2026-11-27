# Changelog

## Documentazione

- Un solo README principale e una guida di installazione in `docs/SETUP.md`.
- Rimossi slogan ripetuti, roadmap e istruzioni interne di pubblicazione.
- Note sul rendering raccolte nel protocollo e nella guida per i contributi.

## 0.4.2

- Layout termico con data grande, conteggio impegni, badge invertito dell’ora,
  titoli in grassetto, puntina e icona note.
- Font bitmap in flash con minuscole e accenti; a capo misurati, nessun framebuffer completo.
- Campione diagnostico a due eventi verificato sulla carta tramite riscontro dell’utente.
- Preparazione pubblica: documentazione riorganizzata, configurazione MAC locale,
  esportazione senza credenziali, dati del dispositivo o cronologia privata.

## 0.4.1

- Intervallo inizio/fine, luogo e descrizione nella dashboard e negli snapshot di stampa.
- Conversione delle descrizioni HTML in testo e mantenimento dei paragrafi.
- Compatibilità con lavori già accodati.

## 0.4.0

- Dashboard italiana con mini calendario, stampa del giorno e del singolo evento.
- Coda FIFO persistente, 16 lavori, ritentativi ogni 30 secondi.
- Polling Calendar da 5 a 60 minuti e stampa opzionale dei nuovi eventi di oggi.
- Programmazione per orario/giorni, configurazione Wi-Fi/IP, recupero AP e mDNS.

## 0.3.0

- Firmware ESP32-C6 con ESP-IDF, NimBLE, Wi-Fi e Google Calendar in sola lettura.
- Provisioning OAuth via USB e stampa giornaliera autonoma.
- Verifiche reali di accesso Google e stampa su MX10.

## 0.1.0

- Strumento Windows per scansione BLE, diagnostica, anteprima e stampa.
- Protocollo/CRC indipendenti, raster monocromatico, annullamento a fine frame.
- Log locali e test automatici del protocollo, driver e GUI.
