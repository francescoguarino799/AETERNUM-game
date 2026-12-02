# Fase 2.14 — Sistema audio

Prima della fase il gioco non aveva alcun sistema audio ([PHASE_2_14_AUDIT.md](PHASE_2_14_AUDIT.md) § 5). Ora ne ha uno
solo, centralizzato.

## 1. Architettura

| Parte | File | Che cosa |
|---|---|---|
| Clip e mixer | `src/audio/audio.{hpp,cpp}` (libreria `aeternum_audio`, senza SDL) | lettura WAV (PCM 8/16/24/32 bit e float 32, mono o stereo, qualsiasi frequenza, ricampionata una volta a 48 kHz stereo); mixer a 16 voci con quattro bus, volume generale, silenzi, playlist della musica; elenco dei suoni (`data/audio/sounds.json`) |
| Dispositivo | `src/app/audio_device.{hpp,cpp}` | sottosistema audio di SDL3, dispositivo di riproduzione predefinito come `SDL_AudioStream` a 48 kHz float stereo, callback che chiede al mixer il buffer successivo, eventi di dispositivo aggiunto o rimosso |
| Gioco | `src/app/application.cpp` (`start_audio`, `apply_audio_prefs`, `play_cue`, `cues_for_notices`), `ui::Context::on_cue` | quando suonare e quanto forte |

**Thread.** Il mixer gira sul thread del dispositivo di SDL. Il thread del gioco cambia solo volumi e voci, sempre sotto il
blocco del mixer, tenuto per la durata di un buffer. Nel callback non c'è nessuna allocazione: il buffer di 250 ms è
allocato una volta all'apertura. Le clip vengono caricate una volta all'avvio, mai a ogni riproduzione.

**Chiusura.** `AudioDevice::close` distrugge lo stream, che ferma il dispositivo e attende il suo thread, e poi chiude il
sottosistema. Lo chiama per primo il distruttore dell'applicazione: non resta nessun thread né handle.

## 2. Categorie

| Bus | Contenuto oggi | Volume predefinito |
|---|---|---|
| Generale | moltiplica tutti | 80% |
| Interfaccia | 8 suoni | 70% |
| Gioco | 4 suoni | 80% |
| Musica | **nessuna traccia** (§ 5) | 60% |
| Ambiente | **nessun suono** | 60% |

Musica e ambiente non hanno contenuti, ma i loro bus esistono, hanno un volume collegato al mixer e le Opzioni dicono che
sono vuoti. Il brief chiedeva i loro controlli; non c'è un suono finto per riempirli.

## 3. I suoni

| Id | Quando | Bus | File |
|---|---|---|---|
| `ui.press` | un pulsante attivato | interfaccia | `assets/audio/ui/press.wav` |
| `ui.select` | una scheda, uno scenario, uno Stato, un salvataggio scelto; un volume regolato | interfaccia | `select.wav` |
| `ui.open` | una finestra modale che si apre | interfaccia | `open.wav` |
| `ui.confirm` | una domanda confermata | interfaccia | `confirm.wav` |
| `ui.error` | un errore (Toast di errore, caricamento non riuscito) | interfaccia | `error.wav` |
| `ui.notify` | un Toast di avviso | interfaccia | `notify.wav` |
| `ui.saved` | salvataggio scritto e verificato | interfaccia | `saved.wav` |
| `ui.loaded` | partita caricata | interfaccia | `loaded.wav` |
| `game.battle` | battaglia iniziata, vinta o persa, esercito distrutto (notizie dello Stato giocato) | gioco | `assets/audio/game/battle.wav` |
| `game.siege` | provincia occupata o liberata | gioco | `siege.wav` |
| `game.diplomacy` | guerra dichiarata, pace, alleanza, patto, matrimonio, proposta ricevuta (dello Stato giocato) | gioco | `diplomacy.wav` |
| `game.event` | evento di corte, successione, fine di un regno, erede, elezione, rivolta (dello Stato giocato) | gioco | `event.wav` |

Regole:
- **Sobrietà.**
  - Nessun suono per l'hover.
  - Lo stesso suono non riparte entro 60 ms (un doppio clic ne fa uno).
  - Al massimo 16 voci: la più vecchia cede il posto.
  - Un gruppo di notizie suona una volta per tipo di fatto.
- **Nessun evento nuovo.** I suoni del gioco vengono dalle notizie che la simulazione scrive già (`sim::notices`). Non è
  stato aggiunto nessun evento e la simulazione non è stata toccata.
- **Mai solo il suono.** Ogni suono accompagna un messaggio scritto: il Toast, la riga sotto il campo del nome, la
  finestra d'errore, il registro.

## 4. Provenienza e licenza dei suoni

I dodici file li scrive `scripts/audio/make_sounds.js` e nient'altro. **Non sono registrazioni e non vengono da fonti
esterne.** Ognuno è la somma di pochi modi smorzati di un oggetto fisico, oppure di rumore filtrato da un seme fisso:
- **legno**: i rapporti di una barretta libera, 1 : 2,76 : 5,40;
- **membrana**: i rapporti di Bessel, 1 : 1,59 : 2,14 : 2,30;
- **bronzo**: i parziali di una campana, 0,5 : 1 : 1,2 : 1,5 : 2;
- **carta**: rumore filtrato.

Le code non sono più lunghe di quelle di una stanza e il picco è a -6 dBFS.

Lo stesso script produce gli stessi byte: `--check` li confronta. Sono un'opera del progetto, senza materiale di terzi.
Non è stata assegnata nessuna licenza CC0 o di pubblico dominio. Sono sobri ma sintetici: sono il primo candidato della
lista per la fase 2.15 ([art_direction_candidates.md](../../../artifacts/phase-2.14/art_direction_candidates.md), A01).

## 5. Musica

Il progetto non ha composizioni originali né tracce con una licenza adatta. Non è stato scaricato nulla.

L'architettura è pronta:
- `data/audio/music.json` è la playlist, vuota;
- ogni traccia deve dichiarare file, titolo, autore, licenza e fonte, e **una traccia senza licenza non viene suonata**;
- il mixer suona la playlist in ordine e ricomincia.

La scelta delle musiche secondo epoche e aree resta da fare.

## 6. Impostazioni

Opzioni → Audio, sia dal menu sia dalla pausa, durante la partita:
- volume generale, interfaccia, gioco, musica, ambiente: da 0 a 100% a passi di 10, con `choice`, quindi anche con le
  frecce;
- tre interruttori: «Silenzia tutto», «Silenzia la musica», «Silenzia gli effetti».

Ogni modifica va subito nel mixer (`apply_audio_prefs`) e viene salvata in `preferences.json`, nella sezione nuova `audio`
(un file di prima della 2.14 prende i valori predefiniti, senza avvisi). Regolare un volume fa sentire un suono di prova a
quel livello. La prima riga dice il dispositivo in uso, o perché non c'è.

## 7. Robustezza, provata

`artifacts/phase-2.14/scripts/s214_audio.txt`, log in `artifacts/phase-2.14/logs/audio_*.log`:

| Caso | Come è stato provato | Risultato |
|---|---|---|
| Dispositivo disponibile | driver «dummy» di SDL (lo stesso codice, in silenzio) | aperto; 12 suoni caricati; le voci partono e il mixer avanza (16 384 campioni miscelati in 300 ms) |
| Nessun dispositivo | `SDL_AUDIO_DRIVER=nessun_driver` | «audio non disponibile: …»; nessun suono parte; la partita si avvia e avanza (`expect-date advanced`); uscita 0 |
| Audio spento | `--no-audio` | come sopra, senza aprire nulla |
| Dispositivo scollegato | l'evento `SDL_EVENT_AUDIO_DEVICE_REMOVED` del dispositivo in uso, mandato come lo manda SDL | lo stream si chiude, le voci si fermano, lo stato dice «dispositivo audio scollegato: il gioco continua senza suono»; la partita continua, il Toast resta scritto |
| Dispositivo di nuovo presente | `SDL_EVENT_AUDIO_DEVICE_ADDED` | il dispositivo predefinito si riapre e i suoni ripartono |
| File mancante, non WAV, troncato, formato non supportato | test `Audio214.BadFilesSayWhyAndNeverThrow` | nessuna eccezione, la causa in parole; il suono non viene caricato, gli altri sì |
| Elenco dei suoni rovinato | test `CueListRefusesBadEntriesAndKeepsTheOthers` | le voci sbagliate rifiutate con la causa, le altre tenute |

**Non provato:** uno scollegamento fisico reale (cuffie staccate) su questa macchina. L'evento è quello che SDL manda in
quel caso; il dispositivo predefinito di SDL3 segue da solo il nuovo predefinito di sistema quando ne esiste uno.

Le esecuzioni automatiche (script, schermate, finestra nascosta) usano il driver «dummy», se `SDL_AUDIO_DRIVER` non dice
altro: le regressioni non suonano sugli altoparlanti del giocatore.

## 8. Test unitari

`tests/test_phase214.cpp`:
- `Audio214.WavFormatsBecomeStereoFloatAtTheDeviceRate`
- `BadFilesSayWhyAndNeverThrow`
- `TheProjectsSoundsLoadAndEveryCueHasItsFile` (durata, margine, descrizione)
- `VolumesMultiplyAndMuteSilences`
- `TheMixerSumsVoicesWithTheirGainsAndClamps`
- `RepeatsAreSoberAndVoicesAreLimited`
- `MutedVoicesRunOnSilentlyAndThePlaylistLoops`
- `CueListRefusesBadEntriesAndKeepsTheOthers`
- `AudioPreferencesRoundTripAndBadValuesFallBack`
