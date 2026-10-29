# AETERNUM — Audit integrale del progetto (29 ottobre 2026)

Audit tecnico, funzionale, storico e visivo di AETERNUM (versione 0.2.0).

**Metodo.** Ispezione del codice e dei dati, suite automatica, prove con il gioco
aperto. Non sono stati modificati codice, dati o test; questi tre documenti sono gli
unici file creati.

Percentuali e pesi sono in [COMPLETION_MATRIX.md](COMPLETION_MATRIX.md); priorità e
criteri sono in [DEVELOPMENT_ROADMAP.md](DEVELOPMENT_ROADMAP.md).

## 1. Condizioni dell'audit

**Repository.**
- Branch `main`, **nessun commit**.
- 230 voci in staging (167 aggiunte, 63 aggiunte e poi modificate), più 173 voci non
  tracciate.
- Nulla è stato toccato.
- Il lavoro di più mesi esiste solo nella cartella di lavoro: non c'è una storia né un
  remoto.

**Gioco aperto.**
- Build `release` (`build\release\bin\aeternum.exe`), avviata ridotta a icona come
  chiesto e poi tenuta fuori dallo schermo, senza focus, per non comparire sopra le
  pagine web.
- Il processo avviato in precedenza (PID 22780) **non era più in esecuzione** all'inizio
  dell'audit, per una chiusura manuale o un'uscita non registrata: non c'era un log per
  saperlo. Riavviato (PID 24740), è rimasto aperto per tutto l'audit.

**Limiti dell'interazione con l'istanza aperta.**
- La finestra è stata catturata con `PrintWindow`: il menu principale si vede correttamente.
- I clic e i tasti simulati (messaggi di finestra) sono **ignorati** da SDL3 quando la
  finestra non ha il focus.
- Dare il focus avrebbe portato il gioco sopra le pagine e gli avrebbe consegnato
  l'input dell'utente, quindi non è stato fatto.
- Sull'istanza aperta sono state verificate quindi solo resa grafica, stabilità e
  risorse.

**Prove interattive.**
- Eseguite con **istanze nascoste dello stesso gioco** guidate da script
  (`--hidden --editor-script`), il metodo documentato dal progetto per i test grafici
  (`docs/editor.md`).
- Mouse, rotella e clic passano per lo stesso `handle()` dell'input reale; gli
  screenshot sono resi dal gioco.
- Salvataggi in una cartella temporanea, mai nella cartella dei salvataggi dell'utente.

Queste prove **non sono un collaudo da parte di una persona**: mancano la percezione e
l'uso reale con mouse e tastiera fisici.

**Non eseguito:** `aeternum_sim` (serve un'autorizzazione separata).

## 2. Prove con il gioco aperto

| N. | Procedura | Atteso | Osservato | Esito | Gravità |
|---|---|---|---|---|---|
| G1 | Avvio della release, cattura della finestra | menu principale | menu completo: Nuova Partita, Carica, Multigiocatore, Opzioni, Enciclopedia, Mod, Crediti, Esci; versione 0.2.0; illustrazione di sfondo | OK | — |
| G2 | Risorse dell'istanza aperta (5 s) | stabile | 662 MB di memoria, 7,5% di un core al menu, «risponde» | OK | — |
| G3 | Clic e Invio simulati sull'istanza aperta | reazione | nessuna reazione (input senza focus ignorato da SDL3) | bloccato | limite della prova |
| G4 | Script: `menu open new_game` | schermata di avvio | «Il mondo nel 1444»: 300 nazioni, 259 giocabili; elenco, ricerca, consigliati, mappa | OK | — |
| G5 | Ricerca «Venezia», selezione, «Gioca» | partita come VEN | scheda di Venezia (Francesco Foscari, doge 1423–1457, 14 province); partita avviata il 1 gennaio 1444 | OK | — |
| G6 | Mappa: clic reale su Venezia e sulla costa iberica | selezione e scheda | VEN, poi COR (Corona d'Aragona) | OK | — |
| G7 | Rotella +3 / −6 | zoom | 36 → 62 → 21 pixel per grado | OK | — |
| G8 | `pick` su Parigi e Costantinopoli | FRA, BIZ | FRA, BIZ | OK | — |
| G9 | 12 schede dello Stato | contenuto reale | Panoramica, Provincia, Governo, Corte, Politica, Società, Economia, Commercio, Guerra, Diplomazia, Storia, Simbolo: tutte popolate | OK | — |
| G10 | Panoramica contro Società di Venezia | stessi dati | **Panoramica: religione e cultura «Non documentato»; Società: «Cristianesimo latino», «Gruppo culturale italiano»** | **difetto** | media |
| G11 | Modalità della mappa: economica, fisica, religiosa | resa e legenda | rese corrette; **la legenda economica dice «commercio, rotte, mercati e risorse non sono simulati»**, falso dopo le fasi commerciali; 1515 province a sviluppo 3–4, 1217 «nessun dato» | **difetto** | bassa |
| G12 | Azioni: dazio 10%, compagnia, embargo su Genova | accettate | tutte accettate, con il messaggio nel diario | OK | — |
| G13 | 90 giorni, poi 400 | tempo, conti, eventi | conti mensili di Venezia (+5,5 d.c.), paci, alleanze, matrimoni dell'IA; armate dell'IA visibili sulla mappa | OK | — |
| G14 | Salvataggio e caricamento (cartella temporanea) | stato uguale | salvato e ricaricato, notifica «Partita caricata»; la schermata «Carica Partita» elenca il file | OK | — |
| G15 | Scheda Commercio di Venezia | dazi, accordi, mercato | dazi e regola corretti; **le concessioni citano il «mercato di Meclemburgo-Pomerania Anteriore»** perché il mercato di Venezia è una cella di 20°×15° che va dalla Francia alla Polonia; **il testo dei pulsanti esce dal pannello** | **difetto** | media (gioco), bassa (grafica) |
| G16 | Entrate doganali con il 10% | visibili | «0,0 duc.» su 0,4 d.c. di merci: la scala del commercio di uno Stato resta minuscola | limite | media |
| G17 | Tesoro di Venezia in 16 mesi | equilibrio | 45 → 145 ducati: il denaro si accumula senza impieghi | limite noto | alta (gioco) |
| G18 | Diplomazia di Genova | embargo e cronologia | «Subito da Venezia», cronologia, opinioni con le cause | OK | — |
| G19 | Dono diplomatico | valuta dello Stato | **l'etichetta dice ancora «10,0 ducati»** | difetto | bassa |
| G20 | Enciclopedia, Carica, Opzioni, Crediti | schermate | funzionanti; ogni voce dell'Enciclopedia «bozza: nessun dato rivisto da una persona» | OK | — |
| G21 | Multigiocatore, Mod, Volume | — | «Non disponibile: in sviluppo»; nessun audio | assente | — |
| G22 | Guerra di Venezia | — | «Nessuna»; 0 uomini all'inizio: nessuna armata iniziale nei dati | limite dei contenuti | media |

Screenshot e registri delle due sessioni si trovano nella cartella temporanea della
sessione, fuori dal repository. Non sono stati aggiunti al progetto.

## 3. Inventario tecnico (codice trovato)

| Area | Righe (cpp+hpp) | Contenuto verificato |
|---|---:|---|
| `app` | 8 460 | ciclo principale SDL3, menu, schermata di avvio, script di prova, interfaccia della scheda |
| `game` | 6 544 | schede dello Stato, HUD, mappe tematiche, miniature 3D, araldica sulla mappa |
| `render` | 2 013 | OpenGL 3.3, terreno, confini, testo |
| `sim` | 14 418 | tempo, economia, valute, merci, rete, mercanti, politica commerciale, crisi, eserciti, diplomazia, dinastie, politica interna, IA, salvataggi |
| `world`, `geo`, `geodata`, `provinces`, `editor` | 13 427 | mappa (2934 province, zone di mare), importatori, editor delle province |
| `history`, `importer`, `sources`, `heraldry`, `export` | 5 825 | dati storici, registro delle fonti, araldica, esportazione |
| `tests` | 17 430 (52 file) | 628 test |

**Infrastruttura.**
- **Salvataggi:** formato 15, migrazioni da 1 a 15, checksum deterministico.
- **CI:** configurata (`.github/workflows/ci.yml`) ma **mai eseguita**: non c'è un
  remoto.
- **Documentazione:** 39 file markdown.

## 4. Stato dei sistemi

Le categorie seguono la classificazione richiesta.

| Sistema | Stato | Categoria |
|---|---|---|
| Motore, rendering, mappa | funzionale | integrato e verificato con screenshot |
| Province e geografia | funzionale tecnicamente, **storicamente provvisorio** | 2888 confini «draft» su unità amministrative moderne; nessuno «verified» |
| Tempo, salvataggi, determinismo | maturo | integrato, testato, osservato |
| Stati del 1444 | parziale | 300 Stati: 275 «draft», 25 «disputed»; 1717 province attribuite, 1217 senza titolare; Americhe quasi vuote |
| Governanti e dinastie | parziale | 170 di 300 con un sovrano storico; gli altri generati e dichiarati tali |
| Politica interna | funzionale nel codice | integrata, testata; **mai giudicata da un giocatore** |
| Economia di base | funzionale | integrata, testata; **non bilanciata**: accumulo dei tesori |
| Moneta, merci, mercati, rete, mercanti, politica commerciale, crisi | funzionale nel codice | integrati e testati (bilanci verificati); **mercati troppo grandi, valori piccoli, nessun collaudo lungo**; in gran parte invisibili al giocatore oltre le schede |
| Diplomazia | funzionale | alleanze, paci, patti, matrimoni, doni, denunce, embarghi, trattati commerciali; IA attiva |
| Eserciti | **parziale** | reclutamento, movimento giornaliero, battaglie, occupazione, morale, rinforzi, comandanti generati; **niente assedi** (le capitali non si occupano), **niente flotte, logistica, rifornimenti, logoramento, obiettivi di guerra** |
| Marina | assente | blocchi navali solo come struttura senza flotte |
| IA | parziale | economia, esercito, diplomazia, dazi; nessuna strategia di lungo periodo |
| Interfaccia | funzionale, densa | 12 schede reali; testo piccolo, alcuni testi tagliati, legende non aggiornate |
| Contenuti dinamici | prototipo | 168 eventi datati, eventi di corte in Lua; nessuna catena di decisioni storiche |
| Audio, multigiocatore, mod | assenti | voci del menu presenti ma «non disponibile» |

## 5. Economia (fasi 1–6): stato reale

- **Bilanci verificati dai test:**
  - merci: identità per provincia, importato uguale a esportato;
  - denaro: Stati più mercanti uguale a zero, ogni mese per 24 mesi sul mondo intero.
- **Ordine mensile documentato e testato:** conti, mercati, finanza, politica, crisi, IA;
  valute ogni anno.
- **`price_level` in uso** nei prezzi nominali e segue il cambio. Nel mondo pacifico **non
  si muove mai**, perché nessuno Stato va in deficit.
- **Scala:** corretta nella fase 6 (prezzi ×20). Il commercio vale comunque solo il 4,6%
  delle entrate: dazi e margini restano piccoli per il singolo Stato (G16).
- **Mercati:** 126 celle di 20°×15°. Dentro una cella gli scambi non hanno costo di
  trasporto: Venezia commercia con la Germania come con Padova (G15).
- **Credito:** mai usato nel mondo, perché il capitale non manca. Compagnie: 3 in 2 anni.
- **Accumulo dei tesori:** non risolto (G17). È il problema strutturale più grave
  dell'economia.
- **Collaudo di lungo periodo:** non eseguito. **Non si può affermare che l'economia sia
  bilanciata.**

## 6. Storia del 1444

- **Mappa: tecnicamente buona, storicamente provvisoria.** Le province derivano da unità
  amministrative moderne (Natural Earth, ISTAT) e **nessun confine è verificato**.
- **Stati e attribuzioni.** Attribuzioni: 1554 attribuite, 199 incerte, 1122 senza
  entità politica identificata. Confidenza delle province: 565 alta, 1050 media, 1319
  bassa.
- **Fonti.** Stati e governanti hanno fonti (Wikipedia, Wikidata) ma **nessuna revisione
  umana**: tutto è «draft» o «disputed».
- **Nel gioco.** Venezia con Foscari (1423–1457) e Costantinopoli bizantina sono corrette
  (G5, G8). Le Americhe sono quasi senza Stati; un'assenza che pesa sul lungo periodo
  (1444–1821).
- **Eserciti iniziali:** nessuno nei dati (G22).
- **Relazioni iniziali:** 15 guerre, 20 vassallaggi, 31 stati imperiali.
- **Risorse economiche:** tutte di progetto, nessuna storica.

## 7. Problemi architetturali e di affidabilità

1. **Nessun controllo di versione effettivo.** Zero commit, CI mai eseguita: un errore
   sul disco perde tutto. È il rischio più grave.
2. **Strumento di collaudo lungo.** `aeternum_sim run` non misura né verifica i bilanci;
   il comando `economy` non installa le fasi commerciali.
3. **Interfaccia mai collaudata da una persona.** Le prove sono screenshot di sessioni
   scriptate.
4. **Simulazione cresciuta per strati.** Le dipendenze di installazione sono implicite e
   l'ordine dei sistemi conta (`install_*`). L'ordine è testato, ma un'aggiunta sbagliata
   fallisce in silenzio.
5. **Accumulo monetario e mercati troppo grandi.** Difetti di modello che toccano tutte le
   fasi economiche.

## 8. Test

- **Eseguita nell'audit:** suite completa su `build/ci`, **628/628** (43 s).
- Nella fase 6 la stessa suite era passata anche su `release` (628/628).
- **Non eseguiti:**
  - `aeternum_sim`: autorizzazione mancante;
  - collaudo di lungo periodo;
  - prova con una persona;
  - CI remota: non c'è un remoto.

## 9. Raccomandazione

**Il prossimo grande sistema dovrebbe essere quello militare**, ma non subito. Prima
servono:
- **P0:** primo commit e CI funzionante; strumento di collaudo lungo; soluzione
  dell'accumulo dei tesori, cioè le spese ricorrenti che la guerra stessa può portare;
- **P1:** mercati regionali più piccoli e logistici, prerequisito della logistica militare.

La guerra di AETERNUM dovrebbe nascere dalla rete già costruita:
- percorsi e capacità della fase 3 come linee di rifornimento;
- merci (cereali, armi) come vettovaglie;
- mercanti e contratti come appalti militari;
- crediti e credibilità come finanza di guerra;
- blocchi navali che finalmente agiscono.

I dettagli sono in [DEVELOPMENT_ROADMAP.md](DEVELOPMENT_ROADMAP.md).
