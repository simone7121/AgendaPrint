# Protocollo MX10

Implementazione originale del protocollo Cat Printer `51 78`, mantenuta separata
da BLE, GUI, Pillow e sistema operativo. Le catture ricevute e i confronti con
progetti pubblici sono fonti distinte; vedi [riferimenti](REFERENCES.md).

## Frame

```text
51 78 | opcode | direzione | lunghezza LE16 | payload | CRC8 | FF
```

Il CRC riguarda il payload: polinomio `0x07`, inizializzazione zero, elaborazione
MSB first, nessuna riflessione o XOR finale. Direzione osservata: `00` TX, `01` RX.

| Comando | Payload | Uso verificato |
| --- | --- | --- |
| A8 | `00` | Richiesta versione firmware |
| A3 | `00` | Richiesta stato grezzo |
| A1 | uint16 little-endian | Avanzamento carta |
| A2 | 48 byte | Riga raster monocromatica da 384 dot |
| AE | `00` osservato in RX | Semantica non verificata |

Esempio catturato di feed da 48 passi: `51 78 A1 00 02 00 30 00 F9 FF`.
I vettori nella suite sono controllati contro le catture, non soltanto contro
un’altra implementazione del medesimo algoritmo.

## Raster e trasporto

Nero = bit 1. Il pixel x usa byte `x/8` e bit `x%8` (LSB first). Ogni riga A2
occupa 56 byte incluso il frame. Il firmware genera una riga da 48 byte alla volta;
non assume un comando per bande e non mantiene l’intero scontrino in RAM.

Servizio AE30, scrittura AE01 senza risposta, notifiche AE02, nessun bonding.
Il MAC è locale e configurabile. Senza indirizzo valido il firmware non avvia la
connessione; l’ordine dei byte dell’indirizzo NimBLE è verificato da test dedicati.

Profilo predefinito: chunk 20 byte, 5 ms dopo ogni chunk, nessuna pausa aggiuntiva
fra righe. Il feed finale A1 da 96 passi è configurabile e segue soltanto un invio
riuscito. Un annullamento ordinario viene applicato dopo un frame completo.
Un errore di scrittura invalida la connessione, evitando riuso di frame parziali.

Il progresso misura dati consegnati al trasporto, non carta completata. Nessun ACK
fisico noto viene assunto. Un ritentativo dell’intero lavoro può duplicare righe.
I messaggi AE, batteria e controllo di flusso restano ipotesi. Non vengono applicati
comandi termici o di velocità hardware non verificati.

## Rendering degli eventi

Il layout usa margini laterali da 18 dot, un badge nero da almeno 86 × 37 dot
per l’ora iniziale e due icone statiche per luogo e note. I dettagli partono da
x=46; le righe successive restano allineate al testo. I campi assenti non occupano
spazio. Date e titoli possono andare a capo.

I glifi proporzionali sono bitmap a 1 bit in flash. Includono minuscole, accenti
italiani e punteggiatura; i caratteri mancanti hanno un glifo sostitutivo visibile.
Gli a capo sono calcolati in dot, conservando i paragrafi. Il renderer mantiene
metadati e piccoli buffer da 48 byte, senza un framebuffer completo.
Le istruzioni per rigenerare font e anteprime sono in [CONTRIBUTING.md](../CONTRIBUTING.md).
