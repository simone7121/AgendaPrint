# Contribuire ad AgendaPrint

## Ambiente

Sviluppo e GUI sono verificati su Windows, Python 3.10+, Tkinter. Per compilare
il firmware installa anche `requirements-firmware.txt`. Non serve una stampante
per la suite automatica.

I test C++ nativi richiedono `g++` nel PATH; il contratto Calendar richiede inoltre
il componente cJSON installato con la toolchain ESP-IDF. Il test della dashboard
richiede Node.js. Se mancano questi strumenti, alcuni test sono saltati: controlla
il riepilogo prima di considerare completa una verifica.

## Verifiche

```powershell
.\.venv\Scripts\python.exe -m pytest -q
.\.venv\Scripts\python.exe -m pip check
.\.venv\Scripts\python.exe main.py --smoke-test
.\.venv\Scripts\python.exe -m tools.firmware_build
```

Per creare una copia pubblica priva di configurazioni personali:

```powershell
.\.venv\Scripts\python.exe -m tools.prepare_release
```

L’archivio creato in `dist/` è una copia del sorgente corrente, non della cronologia.
Estrailo in una cartella nuova per verificare la compilazione senza configurazioni personali.
I file nuovi devono essere aggiunti a Git prima dell’esportazione. Il pacchetto
non include credenziali, build, file locali o cronologia Git.

## Confini del progetto

| Percorso | Responsabilità |
| --- | --- |
| `agendaprint/` | GUI, driver BLE e raster desktop |
| `firmware/src/` | Runtime C6 e moduli C++ portabili |
| `tools/` | Provisioning, build, font e preparazione archivio |
| `tests/`, `firmware/test/` | Test Python e harness nativi simulati |
| `docs/` | Guide, protocollo, hardware e layout |

Mantieni CRC e primitive di protocollo indipendenti da BLE, Pillow, Tk e Windows.
Tk gira sul thread principale; Bleak resta sul proprio loop worker. Tutte le
operazioni BLE passano dal driver e i lavori restano serializzati.
Un annullamento ordinario deve completare il frame in corso.

Ogni modifica al protocollo o al trasporto richiede un test di regressione.
Non introdurre comandi automatici di energia, velocità, standby o lattice senza
misure hardware e una decisione documentata. Distingui sempre catture originali,
misure reali, osservazioni dell’utente e prove simulate.

Mantieni i segreti fuori dai sorgenti, i log nel percorso dati locale e i file di
configurazione personali esclusi da Git. Aggiorna changelog e documentazione
quando cambia un comportamento verificato. I font di terze parti conservano
licenza e attribuzioni proprie.

## Font e anteprime

I font Open Sans inclusi sono input di generazione: il firmware usa solo i glifi
bitmap in flash. Per rigenerarli e verificare il renderer:

```powershell
.\.venv\Scripts\python.exe -m tools.build_receipt_fonts
.\.venv\Scripts\python.exe -m pytest -q tests/test_receipt.py
```

`firmware/test/receipt_preview.cpp`, compilato con `core.cpp`, `receipt.cpp` e
`receipt_text.cpp`, esporta PGM usando il renderer reale. Le varianti coprono
campi assenti, testi lunghi, note con accenti, eventi giornalieri e giorni vuoti.
