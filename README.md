# AgendaPrint

![Illustrazione di AgendaPrint con ESP32-C6 e stampante termica Bluetooth](docs/images/cover.png)

AgendaPrint stampa gli eventi di Google Calendar su una MX10 Bluetooth tramite
una ESP32-C6. Dopo la configurazione USB, funziona senza tenere acceso il PC.

Puoi programmare l’agenda del mattino, stampare i nuovi eventi aggiunti durante
la giornata o scegliere un giorno e un evento dalla pagina web locale. Se la
stampante è spenta, i lavori restano in coda e la scheda riprova a collegarsi.

## Installazione

Servono una **ESP32-C6-DevKitC-1 con flash da 8 MB**, una **MX10 BLE** compatibile
con il protocollo Cat Printer `51 78`, Wi-Fi 2,4 GHz e un account Google.
La configurazione è stata verificata su Windows con Python 3.10+ e un cavo USB dati.
Altre schede e stampanti non sono state provate.

Segui la [guida di installazione](docs/SETUP.md): comprende ambiente Python,
indirizzo della stampante, caricamento del firmware e collegamento a Google.

## Uso

Apri **Apri Dashboard.cmd** per recuperare indirizzo e password della scheda.
Dalla stessa rete puoi accedere a [agendaprint.local](http://agendaprint.local/)
o all’IP mostrato dal programma.

La pagina web contiene calendario, stampa manuale, coda, diagnostica e impostazioni.
L’agenda automatica parte alle **07:00**, tutti i giorni; puoi cambiare orario e giorni.
Il calendario viene controllato ogni **5 minuti**. La stampa dei nuovi eventi di
oggi è opzionale: quando la attivi, gli eventi già presenti non vengono ristampati.

La coda conserva fino a **16 lavori** e ritenta la connessione ogni **30 secondi**.
Un invio interrotto può ripetere righe già stampate: la MX10 non fornisce una
conferma di completamento fisico. Google Calendar è usato in sola lettura.

## Stampa

Ogni evento include intervallo orario, titolo, luogo e descrizione, quando presenti.
Il testo conserva maiuscole, minuscole e accenti italiani e va a capo sulla carta da 384 dot.

![Anteprima raster del firmware con due eventi di esempio](docs/images/receipt-preview.png)

Anteprima generata dal firmware con eventi di esempio. Il campione a due eventi
è stato provato su MX10.

## Documentazione

- [Installazione e configurazione](docs/SETUP.md)
- [Google Calendar e autorizzazione OAuth](docs/GOOGLE_SETUP.md)
- [Strumento desktop Windows](docs/DESKTOP.md)
- [Hardware e verifiche](docs/HARDWARE.md)
- [Protocollo e rendering](docs/PROTOCOL.md)
- [Contribuire](CONTRIBUTING.md) · [Changelog](CHANGELOG.md)

La dashboard usa HTTP Basic ed è destinata a una LAN fidata. Credenziali e coda
sono memorizzate sulla scheda senza cifratura. Leggi [SECURITY.md](SECURITY.md)
prima di condividere log o backup.

## Licenza

Codice: [MIT](LICENSE). Font Open Sans: [Apache-2.0](firmware/assets/fonts/LICENSE.txt),
con [attribuzioni](firmware/assets/fonts/NOTICE.txt). Gli altri riferimenti sono
raccolti in [REFERENCES.md](docs/REFERENCES.md).
