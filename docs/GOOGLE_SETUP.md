# Collegare Google Calendar

AgendaPrint legge gli eventi del calendario principale (`primary`) con il solo
permesso `https://www.googleapis.com/auth/calendar.events.readonly`.
Ogni installazione usa un proprio client OAuth; nessuna credenziale è distribuita.

## Crea il client personale

1. Apri [Google Cloud Console](https://console.cloud.google.com/) e crea o seleziona
   un progetto. Abilita **Google Calendar API** dalla libreria delle API.
2. In **Google Auth Platform**, configura Branding e Audience per il tuo account.
   In Data Access aggiungi soltanto il permesso indicato sopra.
3. Se l’app è External e in Testing, aggiungi il tuo account agli utenti di test.
   Altrimenti il consenso può terminare con `403 access_denied`.
4. In Clients crea un client di tipo **Desktop app** e scarica il JSON.
5. Conserva il JSON in una cartella privata esterna al progetto. La cartella locale
   `secrets/` è supportata ed esclusa da Git, ma non va mai inclusa in una pubblicazione.

In modalità External/Testing, i refresh token con permessi Calendar possono
scadere dopo 7 giorni. Per un uso continuativo valuta le condizioni Google per
il passaggio in produzione e l’eventuale verifica dell’app; AgendaPrint non
esegue queste operazioni al posto tuo.

Fonti: [avvio rapido ufficiale](https://developers.google.com/workspace/calendar/api/quickstart/python),
[permessi Calendar](https://developers.google.com/workspace/calendar/api/auth),
[scadenza dei token](https://developers.google.com/identity/protocols/oauth2#expiration).

## Configura la scheda

Installa le dipendenze del README e carica il firmware. Apri **Configura ESP32.cmd**:

1. Seleziona la porta USB della C6.
2. Scegli il JSON con **Sfoglia**; se esiste un solo JSON in `secrets/`, viene proposto.
3. Inserisci SSID e password della rete Wi-Fi 2,4 GHz.
4. Premi **Autorizza Google e configura ESP32** e completa il consenso nel browser.
5. Attendi conferma e riavvio della scheda, poi controlla lo stato nella dashboard.

In alternativa, da PowerShell, con un percorso privato scelto da te:

```powershell
.\.venv\Scripts\python.exe -m tools.device_setup --port COM4 --client-secrets C:/AgendaPrintSecrets/client.json
```

Sostituisci porta e percorso. Il client deve contenere una configurazione `installed`
e gli endpoint Google. Il helper usa PKCE, stato OAuth e un callback temporaneo su
`127.0.0.1`. Richiede il permesso esatto e un refresh token; autorizzazioni più ampie
non vengono accettate. Non viene scritto un file token sul PC.

## Problemi comuni

| Sintomo | Controllo |
| --- | --- |
| Accesso bloccato / 403 | Account presente negli utenti di test del progetto corretto |
| Client non valido | JSON di tipo Desktop app, API Calendar abilitata |
| Autorizzazione scaduta | Ripeti la configurazione OAuth; controlla modalità Testing |
| Porta occupata | Chiudi monitor seriali, altri launcher e programmi di configurazione |
| Scheda configurata ma offline | SSID/password, rete 2,4 GHz, orologio e accesso Internet |

La conferma USB indica che la configurazione è stata accettata: non certifica
connessione Wi-Fi, accesso Google o stampa. Dopo il riavvio verifica la dashboard.
Per dettagli sulla custodia dei dati vedi [SECURITY.md](../SECURITY.md).
