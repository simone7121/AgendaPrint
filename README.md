# AgendaPrint

![AgendaPrint — Il tuo calendario, su carta](docs/images/cover.png)

**Il tuo calendario, su carta.** AgendaPrint collega Google Calendar a una stampante
termica Bluetooth MX10 attraverso una ESP32-C6. Dopo la configurazione iniziale,
la scheda lavora in autonomia: il computer può restare spento.

## Cosa fa

- Stampa l’agenda giornaliera a un orario e nei giorni della settimana scelti.
- Controlla il calendario ogni 5 minuti e può stampare i nuovi eventi aggiunti per oggi.
- Offre una dashboard locale con mini calendario, stampa del giorno o del singolo
  evento, diagnostica, coda e impostazioni Wi-Fi.
- Conserva i lavori in attesa nella flash. Se la stampante è spenta, riprova la
  connessione ogni 30 secondi, senza scadenza.
- Stampa orario iniziale e finale, titolo, luogo e descrizione. Il layout include
  badge dell’ora, icone, accenti italiani e testo a capo.

Google Calendar viene letto in **sola lettura**. Gli eventi vanno aggiunti tramite
Google Calendar o un altro servizio autorizzato: AgendaPrint non li crea né li modifica.

## Anteprima di stampa

![Agenda dimostrativa con orari, luogo e note](docs/images/receipt-preview.png)

L’anteprima usa dati dimostrativi. Il layout a 384 dot è stato provato su MX10.

## Cosa serve

| Componente | Supporto verificato |
| --- | --- |
| Scheda | ESP32-C6-DevKitC-1 con 8 MB di flash |
| Stampante | MX10 BLE, protocollo Cat Printer `51 78`, raster 384 dot |
| Rete | Wi-Fi 2,4 GHz con accesso a Internet |
| Calendario | Account Google e client OAuth personale di tipo Desktop |
| Configurazione | PC Windows, Python 3.10+ con Tkinter e cavo USB dati |

La stampante comunica via Bluetooth LE: non serve collegarla ai GPIO della scheda.
Altri modelli di stampante o scheda non sono stati verificati.

## Inizia da qui

Scarica il progetto ed esegui questi comandi dalla sua cartella:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt -r requirements-firmware.txt
```

1. Trova il MAC della tua MX10 con lo [strumento desktop](docs/DESKTOP.md).
2. Copia `firmware/src/printer_config.example.h` in
   `firmware/src/printer_config.local.h` e inserisci il MAC. Il file locale è escluso da Git.
3. Segui la [guida firmware](firmware/README.md) per compilare e caricare la C6.
4. Crea il client OAuth seguendo la [guida Google Calendar](docs/GOOGLE_SETUP.md).
5. Apri **Configura ESP32.cmd**, scegli la porta USB e configura Wi-Fi e consenso Google.
6. Apri **Apri Dashboard.cmd** per recuperare l’indirizzo e copiare la password di `admin`.

La dashboard è raggiungibile dalla stessa rete su [agendaprint.local](http://agendaprint.local/)
o tramite l’IP mostrato dalla scheda. Su una nuova configurazione usa DHCP; puoi
impostare un IP statico dalla pagina. Prenota quell’IP anche nel router.

## Impostazioni iniziali

| Impostazione | Valore predefinito |
| --- | --- |
| Calendario | Principale (`primary`) |
| Fuso orario | Europe/Rome, con ora legale |
| Agenda automatica | 07:00, tutti i giorni |
| Controllo eventi | Ogni 5 minuti, regolabile da 5 a 60 |
| Stampa nuovi eventi | Disattivata, attivabile dalla dashboard |
| Coda | Fino a 16 lavori persistenti |

Quando attivi la stampa dinamica, gli eventi già presenti diventano la base di
confronto. Vengono stampati i nuovi eventi di oggi rilevati dopo quella lettura;
le modifiche a eventi già conosciuti non generano una ristampa.

## Documentazione

- [Firmware, caricamento e comandi USB](firmware/README.md)
- [Configurazione Google e problemi di autorizzazione](docs/GOOGLE_SETUP.md)
- [Strumento desktop Windows](docs/DESKTOP.md)
- [Hardware e prove effettuate](docs/HARDWARE.md)
- [Protocollo BLE](docs/PROTOCOL.md) · [Layout termico](docs/THERMAL_LAYOUT.md)
- [Contribuire e verificare le modifiche](CONTRIBUTING.md)
- [Sicurezza e dati locali](SECURITY.md) · [Changelog](CHANGELOG.md)
- [Preparare una pubblicazione](docs/PUBLISHING.md) · [Sviluppi futuri](docs/ROADMAP.md)

## Limiti da conoscere

Il progresso conferma l’invio dei dati, non l’uscita fisica della carta. Un invio
interrotto o un reset nel momento sbagliato può causare una ristampa parziale o
completa. Non esiste una conferma di completamento fisico utilizzabile sulla MX10.

La dashboard usa HTTP Basic ed è pensata per una LAN fidata. Non esporla su Internet.
Le credenziali sulla scheda sono in NVS non cifrata. Le app OAuth Google in modalità
Testing possono richiedere una nuova autorizzazione dopo 7 giorni: dettagli nella
guida Google.

## Licenza

Codice originale: [MIT](LICENSE). I font Open Sans inclusi mantengono la licenza
[Apache-2.0](firmware/assets/fonts/LICENSE.txt), con le relative
[note](firmware/assets/fonts/NOTICE.txt). Vedi anche [riferimenti e attribuzioni](docs/REFERENCES.md).
