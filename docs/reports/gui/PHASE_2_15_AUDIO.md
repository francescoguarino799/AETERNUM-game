# Fase 2.15 — Audio

## 1. Come è stato rivisto

**Nessun ascolto umano** in questa fase: non lo dichiaro. La revisione è fatta su ciò che si misura senza orecchie, con
uno script nuovo, `scripts/audio/analyze_sounds.js`, che legge ogni WAV:
- durata, picco e RMS;
- campioni saturati;
- **coda**: il tempo in cui il suono scende 40 dB sotto il picco;
- frequenza dominante.

Tabelle complete: `artifacts/phase-2.15/audio/analysis_before.md` e `analysis_after.md`.

**Il difetto trovato: code tagliate.** Sei suoni finivano prima di essersi spenti (coda a −40 dB ≈ durata del file). Il
taglio era nascosto da una dissolvenza di 3 ms, ma su un campanello o un tamburo che risuona ancora si sente come un
suono «chiuso», tipico dei suoni sintetici. Nessun campione saturato, picchi fra −6 e −13 dBFS: i livelli erano già
corretti.

## 2. Decisioni per suono

| Id | Materiale | Prima: durata / coda (s) | Dopo: durata / coda (s) | Decisione |
|---|---|---|---|---|
| ui.press | legno duro | 0,09 / 0,09 | 0,11 / 0,09 | **REFINE**: il legno ha il tempo di spegnersi |
| ui.select | legno, più acuto | 0,06 / 0,06 | 0,11 / 0,09 | **REFINE**: finiva a circa −24 dB |
| ui.open | carta | 0,16 / 0,10 | invariato | **KEEP** |
| ui.confirm | due colpi di legno | 0,16 / 0,15 | 0,18 / 0,16 | **REFINE** (stesso legno) |
| ui.error | colpo sordo | 0,20 / 0,19 | 0,34 / 0,30 | **REFINE** |
| ui.notify | campanello di bronzo | 0,90 / 0,89 | 0,78 / 0,55 | **REFINE**: bronzo smorzato prima, file che lo contiene tutto |
| ui.saved | carta e sigillo | 0,23 / 0,13 | invariato | **KEEP** |
| ui.loaded | campanello più grave | 1,10 / 1,09 | 0,80 / 0,55 | **REFINE**, come notify |
| game.battle | due colpi di tamburo | 0,92 / 0,90 | 1,18 / 1,01 | **REFINE**: le membrane risuonano fino in fondo |
| game.siege | pietra e rumore | 0,70 / 0,69 | 1,02 / 0,95 | **REFINE** |
| game.diplomacy | due note di campanello | 1,08 / 0,89 | 0,96 / 0,73 | **REFINE**, come notify |
| game.event | pergamena | 0,42 / 0,19 | invariato | **KEEP** |

Picchi, guadagni e frequenze dominanti non cambiano: il carattere di ogni suono è lo stesso, cambia solo la fine.
Il suono più lungo (battaglia, 1,18 s) resta sotto il limite di 1,5 s del test `Audio214`.

**File.** `scripts/audio/make_sounds.js` (durate e smorzamento del bronzo), WAV rigenerati in `assets/audio/{ui,game}/`;
`node scripts/audio/make_sounds.js --check` dà «all identical» sui file del repository.

## 3. Candidati della 2.14

| Id | Decisione |
|---|---|
| A01 — suoni sintetizzati | **KEEP per ora**: sono coerenti (legno, carta, bronzo, membrana) e ora finiscono bene. Da sostituire con registrazioni di oggetti veri quando ci saranno; nessuna registrazione è stata cercata o aggiunta |
| A02 — musica | **nessuna**, come prima: `data/audio/music.json` ha la lista vuota. Nessuna composizione con licenza trovata in questa fase; non si mette musica generata spacciandola per d'epoca |

## 4. Prove

- `aeternum_tests` filtrati su audio, suoni e mixer: 14/14 su CI e Release dopo la rigenerazione.
- Suite complete: `PHASE_2_15_REPORT.md`.
- Lo script `s214_audio` (driver «dummy»: stesso mixer, in silenzio) nelle regressioni.

## 5. Limiti

- Nessuno ha ascoltato i suoni nuovi. Le misure dicono che le code non sono più tagliate, non che il suono è bello.
- Il driver di prova è «dummy»: il suono reale sul dispositivo del giocatore non è stato registrato.
