# Hardware e verifiche

## Configurazione verificata

| Componente | Dettaglio |
| --- | --- |
| Scheda | ESP32-C6-DevKitC-1, 8 MB flash |
| Stampante | MX10 BLE, firmware osservato 1.0.11 |
| Protocollo | Cat Printer `51 78`, 384 dot, 48 byte per riga |
| Trasporto | AE30 / AE01 write without response / AE02 notify |
| Invio | Chunk 20 byte, pausa 5 ms, feed finale 96 passi |
| Firmware AgendaPrint | 0.4.2, ESP-IDF 5.5 |

Non basta il nome MX10 o l’uso di Fun Print per garantire compatibilità: esistono
stampanti con protocolli differenti. Il driver seleziona il MAC configurato;
non filtra soltanto per UUID pubblicizzato, perché l’unità osservata annuncia AF30.

## Prove reali e riscontri sulla carta

- Connessione Windows, enumerazione GATT e letture firmware/stato con CRC valido.
- Su C6: provisioning USB, Wi-Fi, NTP, OAuth e lettura reale di Google Calendar.
- L’utente ha confermato stampa autonoma dell’agenda, margine finale e stampa
  programmata del mattino.
- Il campione a due eventi della 0.4.2 è stato inviato dalla C6. L’utente ha
  confermato leggibilità di badge invertito, icone e note, senza tagli in fondo.
- Dashboard, intervalli orari, luogo e descrizione sono stati controllati nel browser.

I riscontri sulla carta sono osservazioni dell’utente; non sono misure strumentali.
Build 0.4.2: RAM statica 44.360 byte; firmware 1.694.557 byte nella partizione app da 3 MB.

## Prove simulate

La suite usa i moduli C++ reali con confini HTTPS/BLE simulati e test Python/Tk.
Copre CRC, framing, errori, annullamento, coda persistente, indici corrotti, reset,
300 ritentativi, deduplicazione e rendering. Le anteprime native includono testi
lunghi, accenti, note multilinea, campi assenti, evento giornaliero e giorno vuoto.
Queste prove non sostituiscono il controllo fisico della stampante.

## Punti ancora da verificare

- Recupero fisico della coda dopo spegnimento e riaccensione della MX10.
- Significato dei byte batteria/stato e dei messaggi AE; nessuna percentuale dedotta.
- Controllo di flusso, capacità del buffer, feed in millimetri e massima velocità affidabile.
- Notifiche firmware/stato sul C6: assenti nell’unità provata, nonostante la stampa funzioni.

Non sono introdotti comandi automatici di energia, densità, standby o lattice.

## Documentazione Espressif

- [C6: guida, pinout e schemi per revisione](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32c6/esp32-c6-devkitc-1/user_guide.html)
- [S3: documentazione di riferimento](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.0.html)

Il progetto attuale usa C6. Per i collegamenti considera sempre la revisione fisica
della tua scheda; non applicare automaticamente il pinout S3 alla C6.
