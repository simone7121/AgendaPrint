# Preparare una pubblicazione GitHub

La cartella di lavoro può contenere credenziali, backup e una cronologia locale
con riferimenti personali. Non caricarla trascinandola integralmente su GitHub.

## Crea il pacchetto pubblico

Dalla radice del progetto:

```powershell
.\.venv\Scripts\python.exe -m tools.prepare_release
```

Il comando esporta solo i file versionati correnti ammessi, controlla nomi e
contenuti sospetti e genera `dist/AgendaPrint-source.zip`. Non include `.git`,
segreti, configurazione MAC locale, ambiente Python, build, log o dump del dispositivo.
Non include i dati cancellati che esistono soltanto nei vecchi commit.

Se hai modifiche o nuovi file da pubblicare, verifica prima il contenuto dell’indice
Git: lo strumento considera i percorsi versionati e legge i file attuali su disco.
Non inserisce automaticamente file ignorati o nuovi file non aggiunti a Git.

## Pubblica da una copia nuova

1. Estrai l’archivio in una cartella nuova e controlla README, immagini e licenze.
2. Verifica che copertina e anteprime del README siano presenti e visibili.
3. Crea il repository GitHub di destinazione.
4. Inizializza Git nella cartella estratta, verifica nome/email autore e crea il
   primo commit. Collega il nuovo remote e pubblica quella copia.

Non fare push della vecchia cronologia privata: la pulizia dei file correnti non
riscrive i commit precedenti. Nessuna cronologia viene eliminata o riscritta dal
comando di preparazione. Il progetto non include credenziali Google comuni:
ogni utilizzatore deve creare il proprio client OAuth.

## Prima di una release

- Esegui i test e `pip check` seguendo [CONTRIBUTING.md](../CONTRIBUTING.md).
- Compila da una copia senza `printer_config.local.h`; il firmware deve compilare
  ma non collegarsi a una stampante finché il MAC non viene configurato.
- Controlla che immagini e documenti non mostrino eventi, SSID o dati personali.
- Mantieni le licenze MIT e Open Sans incluse nel pacchetto.
- Distribuisci il sorgente, non un dump della scheda già configurata.
