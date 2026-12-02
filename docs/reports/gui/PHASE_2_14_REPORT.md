# Fase 2.14 — Visual Polish, Accessibility & Audio: rapporto

1 dicembre 2026. **Esito: COMPLETATA CON RISERVE** (§ 17).

Documenti della fase:
- [PHASE_2_14_AUDIT.md](PHASE_2_14_AUDIT.md) (stato verificato prima);
- [PHASE_2_14_VISUAL_AUDIT.md](PHASE_2_14_VISUAL_AUDIT.md) (24 voci con il loro stato);
- [PHASE_2_14_VISUAL_POLISH.md](PHASE_2_14_VISUAL_POLISH.md);
- [PHASE_2_14_ACCESSIBILITY.md](PHASE_2_14_ACCESSIBILITY.md);
- [PHASE_2_14_ANIMATIONS.md](PHASE_2_14_ANIMATIONS.md);
- [PHASE_2_14_AUDIO.md](PHASE_2_14_AUDIO.md);
- [PHASE_2_14_SAVE_LOAD_UX.md](PHASE_2_14_SAVE_LOAD_UX.md);
- [PHASE_2_14_PERFORMANCE.md](PHASE_2_14_PERFORMANCE.md).

Prove in `artifacts/phase-2.14/`: script, log, schermate, misure, `contrast.md`, `art_direction_candidates.md`.

In ogni sezione si distingue fra ciò che è **implementato**, ciò che è **provato** (e come) e ciò che **non è
disponibile**.

## 1. Schermate revisionate

Menu principale, Scenari, selezione della nazione (rifatta), Salva, Carica, caricamento in corso, finestre di conferma
ed errore, pausa, Opzioni (nuova sezione Audio), pannello della nazione (Diplomazia), HUD, provincia, battaglia, scheda
Guerra, Toast, suggerimenti. Problemi trovati e corretti: [PHASE_2_14_VISUAL_AUDIT.md](PHASE_2_14_VISUAL_AUDIT.md)
(18 corretti, 3 aperti a bassa gravità, 3 conformi).

## 2. Componenti modificati

| Componente | Modifica |
|---|---|
| `ui::text_field` | cursore mobile, selezione, appunti, Canc, clic nel testo, scorrimento al cursore |
| `ui::button` | hover graduale; suono alla pressione (`ButtonOptions::cue`) |
| `ui::confirm` | nessuna barra di scorrimento per un arrotondamento; suono della conferma |
| `ui::Context` | `TextInput`, Backspace/Canc, Ctrl+A/C/X/V, appunti, `reduced_motion`, `dt`, `ease`, `appear`, `on_cue`; focus trattenuto nella finestra aperta per ultima; il tasto che apre una finestra non preme il suo pulsante; suggerimento del focus accanto alle righe larghe |
| `tab_bar` | suono della scelta |
| Schermata delle nazioni | rifatta sui componenti (`draw_start_ui`, `start_handle`) |

## 3. Animazioni integrate

Hover (100/120 ms), finestre modali (180 ms), pagine del menu (160 ms), cursore che lampeggia. Restano quelle esistenti:
Toast, pannello della nazione, ingresso del menu, sfondo. Cambio di scheda e filtri sono istantanei per scelta.
[PHASE_2_14_ANIMATIONS.md](PHASE_2_14_ANIMATIONS.md).

## 4. Impostazioni di accessibilità

- **«Riduci animazioni»** (Opzioni → Interfaccia): toglie il movimento non necessario, mentre i cambiamenti di stato
  restano immediati. Provato da un test e da una schermata.
- **Navigazione completa da tastiera**, provata con `s214_keyboard`: nessun clic, dal menu al caricamento.
- **Senza audio**: i messaggi sono gli stessi, provato in tre modi.

## 5. Verifiche di contrasto

`scripts/ui/contrast_check.js`: le 41 coppie del tema (9 aggiunte in questa fase) e 18 verifiche delle fasi 2.13–2.14
superano tutte WCAG 2.2 AA (`artifacts/phase-2.14/contrast.md`). La palette non è stata cambiata.

## 6. Tastiera

| Prova | Esito |
|---|---|
| `s214_keyboard` (menu → scenario → nazione → Gioca → pausa → Salva con nome → Carica con domanda), solo tasti | superato (CI e Release, finestra 1600×900) |
| `s213_keyboard` | superato |
| Difetti trovati dalla prova e corretti | Tab che usciva da una domanda sopra una pagina; Invio che apriva una domanda e la annullava subito; ordine del Tab invertito nella barra delle nazioni; focus assente sul campo della pagina Salva |
| Test | `Accessibility214.*` (3), `TextField214.*` (3), `UiAccessibility.*` (fasi precedenti) |

## 7. Lettori di schermo

**Non supportati.** SDL3 non espone l'interfaccia disegnata in OpenGL alle API di accessibilità dei sistemi. Non è stato
dichiarato né provato nulla ([PHASE_2_14_ACCESSIBILITY.md](PHASE_2_14_ACCESSIBILITY.md) § 8).

## 8. Audio integrato

Un solo sistema:
- libreria `aeternum_audio` (WAV, mixer, elenco dei suoni);
- dispositivo SDL3 (`AudioDevice`);
- 12 suoni: 8 dell'interfaccia e 4 di gioco, legati a fatti che il gioco scrive già;
- nessun evento nuovo nella simulazione.

[PHASE_2_14_AUDIO.md](PHASE_2_14_AUDIO.md).

## 9. Provenienza e licenza dei suoni

Scritti da `scripts/audio/make_sounds.js` (sintesi deterministica di modi di legno, membrana, bronzo e di rumore filtrato).
Opera del progetto, senza materiale di terzi; nessuna licenza CC0 o di pubblico dominio assegnata.

**Non sono registrazioni**: sono il primo candidato per la 2.15.

**Musica: nessuna.** Il progetto non ne ha con una licenza adatta e non è stato scaricato nulla. La playlist è pronta e
vuota.

## 10. Categorie audio

Generale, Interfaccia (8 suoni), Gioco (4), Musica (0 tracce), Ambiente (0 suoni). Tutte collegate al mixer, regolabili e
salvate. Musica e ambiente dicono di essere vuoti.

## 11. Dispositivo assente e gioco senza audio

| Caso | Provato con | Esito |
|---|---|---|
| Nessun dispositivo | `SDL_AUDIO_DRIVER=nessun_driver` | gioco avviato, partita che avanza, uscita 0, motivo nelle Opzioni |
| `--no-audio` | opzione | lo stesso |
| Dispositivo scollegato e ricollegato | eventi SDL veri del dispositivo in uso | stream chiuso, gioco avanti, riaperto al ritorno |
| File rotti | test | causa in parole, nessuna eccezione |
| Scollegamento fisico reale | — | **non provato** su questa macchina |

## 12. Campo del nome e caricamento

**Campo.** Funzioni complete e protezioni del nome invariate. Il percorso da tastiera salva con il nome scritto.

**Caricamento.**
- **Fase 1** (lettura, integrità, ricostruzione) su un altro thread: circa 1 s, con il tempo trascorso e «Annulla».
- **Fase 2** (sostituzione) sul thread del gioco: 150–175 ms.
- **Nessuna percentuale**, perché `src/sim` non la fornisce e non è stato modificato per questo.

[PHASE_2_14_SAVE_LOAD_UX.md](PHASE_2_14_SAVE_LOAD_UX.md).

## 13. Schermate

`artifacts/phase-2.14/screens/`: 80 PNG, cioè 20 aree per 4 misure:
- 1280×720 al 150%;
- 1366×768 al **120%** (125% non è un passo della scala);
- 1920×1080 al 100%;
- 2560×1440 al 150%.

| Area del brief | File |
|---|---|
| 1 Menu | `*_01_main_menu` |
| 2 Scenari | `*_02_scenarios` |
| 3 Nazioni | `*_03_nations` |
| 4 Salva | `*_04_save_selection` (Ctrl+A), `*_04b_save_typed` |
| 5 Carica | `*_05_load`, `*_05b_loading` (fase 1 e «Annulla») |
| 6 HUD | `*_06_hud` |
| 7 Pannello della nazione | `*_07_nation_panel` |
| 8 Provincia | `*_08_province` |
| 9 Guerra | `*_09_war_battle`, `*_09b_war_tab` |
| 10 Diplomazia | `*_10_diplomacy` |
| 11 Opzioni audio | `*_11_options_audio` |
| 12 Focus da tastiera | `*_12_focus_menu`, `*_12b_focus_nations` |
| 13 Finestra e suggerimento | `*_13_modal`, `*_13b_tooltip` |
| 14 Animazioni ridotte | `*_14_reduced_motion_pause` |
| 15 Notifiche | `*_15_notifications` |

Guardate dall'assistente:
- tutte quelle a 1920×1080;
- a 1280×720: menu con il focus, nazioni, opzioni audio, carica, salva, errore;
- a 2560×1440: carica;
- a 1366×768: «Continua» spenta.

Due difetti sono stati trovati solo sulle schermate a 1280×720 della build finale (V21, V22), corretti, e le schermate
rifatte. Le altre non le ho guardate una per una.

## 14. Test

| Suite | Risultato |
|---|---|
| CI | **1490 test: 1489 superati, 1 saltato** (`Grib.ReadsARealEra5FileWhenOneIsGiven`, senza file ERA5); erano 1473 |
| Release | **1490 test: 1489 superati, 1 saltato** (lo stesso) |
| Nuovi (`tests/test_phase214.cpp`) | `Audio214.*` (9), `TextField214.*` (3), `Animation214.*` (2), `Accessibility214.*` (3) |
| Cambiati | `PoliticalMap.P10_CardReadsTheCampaignModel`, `History.StateCardShowsWhatIsKnownAndSaysWhatIsNot`: l'etichetta «Signore di» con la maiuscola (V09) |

## 15. Regressioni

- **Script della fase sulla build Release finale:**
  - `run214` (4 misure) e `s214_keyboard`;
  - `run213`: 4 misure, «Continua» spenta e tastiera;
  - `s214_audio` nei tre modi.

  Tutti superati, 0 errori.
- **`regress214.sh` (build CI, 2.3–2.14): 32/32, 0 errori**, sulla build finale. Una esecuzione precedente aveva fallito per una causa
  ambientale:
  - lo script usava la variabile `TMP`, che su Windows è la cartella temporanea di sistema;
  - lì i salvataggi delle esecuzioni precedenti restano, quindi le pagine Salva chiedevano, giustamente, se sostituire
    un file con lo stesso nome.

  Ora ogni esecuzione usa una cartella propria e nuova. Le copie adattate della 2.3 accettano anche quella domanda
  (`try-click`).

## 16. Prestazioni

Nessuna regressione misurabile del pannello della nazione e della barra superiore con animazioni e audio attivi, nello
stesso binario e nella stessa sessione ([PHASE_2_14_PERFORMANCE.md](PHASE_2_14_PERFORMANCE.md)). Una prima misura fatta
mentre la macchina compilava è stata scartata e conservata a parte.

## 17. Riserve

| Gravità | Riserva |
|---|---|
| Media | **Suoni sintetici, nessuna musica**: il sistema è completo ma i contenuti sono provvisori o assenti (A01, A02 per la 2.15) |
| Media | **Lettori di schermo non supportati** (limite di SDL3) |
| Media | **Scollegamento fisico del dispositivo non provato**: provato con l'evento di SDL |
| Bassa | **Caricamento senza percentuale** (solo fase e tempo); la fase 2 non si può annullare |
| Bassa | **125% non disponibile**; misure provate al 120% |
| Bassa | **Audit visivo**: V14 (metadati a 12 unità), V15 (testo vuoto ridondante), V16 (scheda Scenari doppia) aperti |
| Bassa | **Schermate guardate in parte** (§ 13) |
| Bassa | **Misura delle prestazioni** fatta prima delle ultime correzioni, che non toccano le parti misurate |

## 18. Stato di Git

| Voce | Stato |
|---|---|
| Ramo e commit | `main` a `68796ca`, invariati |
| Voci in `git status` | 475 (464 all'inizio): modifiche locali precedenti conservate |
| `src/sim/` | nessuna modifica in questa fase |
| Salvataggi | quelli del giocatore (`%APPDATA%\AETERNUM\AETERNUM\saves`) non toccati; le prove usano cartelle proprie |
| Commit, push, cambi di ramo, `reset`, `clean` | nessuno |
| Processi del gioco | nessuno aperto |
| Fase 2.15 | non avviata |
