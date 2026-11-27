# Sicurezza e dati locali

AgendaPrint è pensato per un dispositivo personale in una rete locale fidata.
Non esporre la porta HTTP del dispositivo su Internet.

## Dove risiedono i dati

- Il client OAuth Desktop resta nel percorso privato scelto sul PC.
- Il helper non salva un file token sul PC; trasferisce le credenziali via USB.
- Password Wi-Fi, client OAuth e refresh token risiedono in NVS **non cifrata**.
- La coda SPIFFS contiene copie degli eventi da stampare, incluse descrizioni e luoghi.
- I log desktop risiedono in `%LOCALAPPDATA%/AgendaPrint/logs` e possono contenere
  testo/raster. I backup della flash possono contenere tutte le credenziali.

Chi ha accesso fisico a USB o flash può leggere informazioni sensibili. Prima di
cedere la scheda, revoca l’accesso Google e cancella i dati con una procedura di
ripristino appropriata. La password web non protegge la lettura fisica della flash.

## Controlli presenti

Google usa HTTPS con verifica del certificato e il solo scope eventi in lettura.
Il consenso desktop usa PKCE e stato OAuth. La pagina usa HTTP Basic con password
casuale per dispositivo; le modifiche richiedono anche un header dedicato.
Eventi e descrizioni vengono mostrati come testo. Non c’è CORS aperto.
La rete di recupero è protetta dalla stessa password web.

## Condividere il progetto o una segnalazione

Non allegare JSON OAuth, password, token, dump flash/NVS, snapshot di eventi o log
non controllati. Usa `tools.prepare_release` per generare il pacchetto pubblico.
I controlli automatici riducono gli errori comuni, ma non certificano l’assenza di
ogni possibile informazione privata. Se una credenziale è stata pubblicata,
revocala: rimuoverla soltanto dal file corrente non la elimina dalla cronologia.

Per una vulnerabilità usa, se disponibile sul repository GitHub pubblicato,
**Security → Report a vulnerability**. Evita issue pubbliche con credenziali o
informazioni personali; questa copia del progetto non contiene un indirizzo di
segnalazione privato configurato.
