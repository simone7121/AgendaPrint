# Layout dell’agenda termica

Il layout segue il [mockup di riferimento](reference/mockup_agenda_termica.png).
La larghezza reale del driver è 384 dot (`Row` da 48 byte).

| Elemento | Misura |
| --- | --- |
| Margini | 18 dot per lato, 22 sopra, 20 sotto più feed |
| Testata | Titolo centrato, giorno/mese grande, giorno della settimana/anno/conteggio |
| Divisori | 3 dot dopo la testata, 2 fra eventi |
| Ora iniziale | Bianco su badge nero, minimo 86 × 37 dot |
| Titolo evento | Font bold, input 33 px, a capo misurato |
| Luogo / note | Icone 17 × 20 e 17 × 19 dot; testo a x=46 |

Se un campo non è presente, la relativa sezione non compare. Le righe successive
di luogo e note sono allineate al testo. Titoli e date possono occupare più righe.
I casi senza orario e senza eventi mostrano «Tutto il giorno» e «Nessun impegno».

## Font e memoria

Minuscole, maiuscole, accenti italiani e punteggiatura vengono conservati.
I glifi proporzionali sono bitmap a 1 bit in flash, senza antialiasing, generati
prima della compilazione dai font Open Sans inclusi. Non si caricano font da rete.
Pillow è usato soltanto dallo strumento di generazione sul PC.

Gli a capo usano la larghezza effettiva dei glifi, non il numero di caratteri.
Il generatore conserva i paragrafi e spezza una parola solo quando non può entrare.
Caratteri non disponibili hanno un glifo sostitutivo visibile.

Il renderer mantiene metadati delle righe e piccoli buffer da 48 byte, senza
framebuffer completo. Le bitmap dei glifi occupano 67.217 byte, più i metadati in
flash. Restano i limiti di 100 eventi e 16000 righe per scontrino.

## Rigenerare e controllare

```powershell
.\.venv\Scripts\python.exe -m tools.build_receipt_fonts
.\.venv\Scripts\python.exe -m pytest -q tests/test_receipt.py
```

`firmware/test/receipt_preview.cpp` può essere compilato con `core.cpp`, `receipt.cpp`
e `receipt_text.cpp` per esportare PGM usando il renderer reale. Le varianti includono
campi assenti, testi lunghi, note con accenti, evento giornaliero e agenda vuota.

La stampa diagnostica usa due eventi dimostrativi del 28 novembre 2026 e non
modifica Google Calendar. L’utente ha confermato sul foglio badge, icone, note e
margine finale leggibili; gli altri casi sono verificati con anteprime native.
I font hanno [licenza Apache-2.0](../firmware/assets/fonts/LICENSE.txt).
