# Fase 2.15 — Art Direction Refinement & Anti-AI-Slop Pass: rapporto finale

**Esito: COMPLETATA CON RISERVE.** Le riserve sono nella sezione 5.

## 1. Che cosa è cambiato nel gioco

| Modifica | File | Prova |
|---|---|---|
| La città assediata in 3D compare solo a zoom vicino; da lontano resta il segno compatto | `src/app/miniature_ui.cpp` (una riga) | `screens/before` contro `after`, `*_13/14/15_siege_*` |
| I pannelli hanno un filo d'oro; l'ornamento resta su finestre e documenti | `src/ui/components.cpp`, test `OnlyModalWindowsUseTheOrnament` | `after/*_08`, `*_11`, `*_12`; `after_s214/*_13_modal` |
| «Continua» usa l'icona `play`, non più l'orologio della mappa dell'evoluzione | `src/ui/icons.cpp` (una riga) | `after/2560x1440_150_01_main_menu.png` |
| Otto suoni rigenerati con la coda intera (nessuno finiva spento) | `scripts/audio/make_sounds.js`, `assets/audio/{ui,game}/*.wav` | `artifacts/phase-2.15/audio/analysis_{before,after}.md` |
| Strumento di misura dei suoni | `scripts/audio/analyze_sounds.js` (nuovo) | idem |

**Non toccati:**
- `src/sim/`, la logica di gioco e i salvataggi del giocatore;
- le classificazioni araldiche e le scorciatoie;
- i token del tema;
- le dipendenze: nessun framework né libreria nuova.

## 2. Documenti

| Documento | Contenuto |
|---|---|
| `PHASE_2_15_AUDIT.md` | audit globale: 21 voci con decisione KEEP/REFINE/REPLACE/REBUILD e gravità |
| `PHASE_2_15_ART_DIRECTION.md` | regole: 60/25/15, due caratteri, ornamento solo per i momenti formali, scala dei disegni sulla carta, elenco anti-slop |
| `PHASE_2_15_REFERENCE_CATALOG.md` | 6 carte del Rijksmuseum (pubblico dominio), 2 tughra del Met (pubblico dominio), EU4 solo come principi scritti |
| `PHASE_2_15_UI_REFINEMENT.md` | decisioni sui candidati A01–A10 della 2.14 |
| `PHASE_2_15_CARTOGRAPHY.md` | C01–C09 |
| `PHASE_2_15_HERALDRY_FLAGS.md` | stato dei 171 simboli, i tre disegni Figma AI, l'insegna provvisoria |
| `PHASE_2_15_ICONOGRAPHY.md` | 58 nomi su 49 glifi, i glifi condivisi uno per uno |
| `PHASE_2_15_AUDIO.md` | 12 suoni, decisione per suono, misure prima e dopo |
| `PHASE_2_15_FIGMA.md` | perché Figma non è stato scritto, la specifica locale al suo posto |
| `PHASE_2_15_VISUAL_QA.md` | matrice delle schermate, che cosa è stato guardato |
| `PHASE_2_15_PERFORMANCE.md` | banco della 2.14 sulla build finale |

Prove in `artifacts/phase-2.15/`:
- `screens/before` (24), `screens/after` (51), `screens/after_s214` (80);
- `scripts/`, `logs/`, `audio/`, `benchmarks/`, `figma/`.

## 3. Verifiche, tutte eseguite sulla build finale

| Verifica | Risultato |
|---|---|
| Build CI e Release | compilate |
| `aeternum_tests` CI | 1490 test: 1489 passati, 1 saltato (`logs/tests_ci.log`) |
| `aeternum_tests` Release | 1490 test: 1489 passati, 1 saltato (`logs/tests_release.log`) |
| Test audio dopo l'ultima rigenerazione dei suoni (CI e Release) | 14/14 |
| `make_sounds.js --check` | all identical |
| `aeternum_heraldry check --report` | 0 errori, 3 avvertenze già note |
| `scripts/ui/contrast_check.js` | tutte le 41 coppie sopra il minimo |
| `s215_views` a 1280×720 150 %, 1366×768 120 %, 1920×1080 100 %, 2560×1440 150 % | exit 0, 0 errori |
| `s215_siege` a 1920×1080 | exit 0, 0 errori |
| `s214_views` alle quattro dimensioni | exit 0, 0 errori |
| Regressioni 2.3–2.14 (`regress215.sh`: 33 esecuzioni, incluse tastiera 2.13 e 2.14, audio 2.14) | 33/33 exit 0 e 0 errori; nomi corretti, 0 lettere vietnamite mancanti, 142 simboli caricati |
| Banco delle prestazioni (3 giri) | nessuna regressione distinguibile dal rumore |
| Processi del gioco aperti alla fine | nessuno |
| Salvataggi del giocatore (`%APPDATA%\AETERNUM\AETERNUM\saves`) | invariati (data 10 novembre 2026) |

**Ordine delle verifiche.** Le suite complete sono state eseguite prima dell'ultima modifica (le durate dei due suoni di
legno). Dopo quella modifica sono stati rieseguiti:
- i test audio;
- il controllo dei file;
- le regressioni.

La modifica tocca solo file WAV, letti dal repository. Il 125 % non è stato provato: la scala non ha quel passo.

## 4. Decisioni principali

- **Tenere quasi tutto.** Il linguaggio visivo era già sobrio. L'aspetto artificiale veniva da due cose:
  - l'ornamento ripetuto su ogni pannello;
  - un disegno 3D fuori scala.

  Sono state corrette solo queste.
- **Non sostituire l'onestà con la decorazione.** L'insegna provvisoria delle 158 nazioni senza simbolo resta. Non ci sono
  stemmi né musica generati al loro posto.
- **Nessuna immagine di riferimento nel gioco.** Musei ed EU4 sono serviti solo per decidere.

## 5. Riserve

1. **Figma non modificato.** Posto View sul piano Starter e limite di chiamate MCP raggiunto. Al suo posto c'è una
   specifica locale (`artifacts/phase-2.15/figma/`).
2. **Riferimenti incompleti.**
   - L'API del Met risponde 410, quindi nessun oggetto nuovo.
   - Nessuna carta portolanica né del Quattrocento: le carte del Rijksmuseum sono del 1585–1670.
3. **Nessuna revisione umana:**
   - nessuno ha ascoltato i suoni nuovi;
   - le schermate le ho guardate io (Claude);
   - i tre stemmi Figma AI e i 53 «ricostruzione documentata» restano non verificati.
4. **Aperti:**
   - C01b, la città assediata copre il nome della provincia anche da vicino;
   - C04, densità delle miniature a zoom mondiale;
   - «Consigliati» (A05);
   - «0 fps» nelle schermate nascoste, da verificare;
   - V14–V16 della 2.14.
5. **Suoni ancora sintetizzati, nessuna musica.**
6. **Prestazioni confrontate con la 2.14 fra due sessioni diverse**, una sola macchina, GPU non rimisurata.

Nessuna fase successiva è stata iniziata.
