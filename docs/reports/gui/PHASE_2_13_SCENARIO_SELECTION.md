# Fase 2.13 — Selezione dello scenario

Codice: `src/game/main_menu.*` (`ScenarioInfo`, `list_scenarios`, `scenario_status_label`, `scenario_region_label`),
`src/app/save_ui.cpp` (`draw_scenarios_page`, `prepare_scenario_preview`, `open_scenarios`), `src/app/start_ui.cpp`
(apertura sullo scenario scelto, ritorno). Test: `SaveCatalog.ScenariosCarryOnlyWhatTheirFilesSay`, `ShellPagesOfPhase213`.

## 1. Scenari realmente disponibili

In `data/campaigns/` ce ne sono due, gli stessi di prima della fase. **Non ne è stato aggiunto né simulato nessuno.**

| | `world_1444` | `demo_1444` |
|---|---|---|
| Titolo | Mondo, 1º gennaio 1444 | Dimostrazione: Italia, 1444 |
| Stato dei dati | bozza (`draft`): attribuzioni da verificare | dimostrativo (`demo`): non storico, per le prove |
| Data iniziale | 1 gennaio 1444 | 1 gennaio 1444 |
| Data finale | 31 dicembre 1821 | 31 dicembre 1821 |
| Nazioni | 300, di cui 259 avviabili | 13 |
| Province con un titolare | 1717 | dal file |
| Regione | 7 macroregioni (Europa 142, Asia 89, Africa 45, America meridionale 11, Mesoamerica 9, Oceania 3, America settentrionale 1) | non indicata nei dati |
| Versione dei dati | SHA-256 di `campaign.json` (prime 12 cifre), generato da `data/history/1444` | SHA-256 di `campaign.json`, scritto a mano |

## 2. Da dove viene ogni dato

Nessun valore è inventato: quello che i dati non danno resta «non indicato nei dati».

| Campo | Fonte |
|---|---|
| ID | il nome della cartella, lo stesso che usano `--campaign` e il caricatore |
| Titolo, stato, data iniziale, descrizione | il file dello scenario |
| Data finale e periodo | `data/rules/time.json` `end_date`: è la regola del calendario, uguale per ogni scenario, e la scheda lo dice |
| Nazioni avviabili | `can_start_with`, la stessa regola della schermata delle nazioni (almeno una provincia) |
| Province | le province che il file assegna a un titolare |
| Regione | il campo `region` delle nazioni del file, raggruppato per macroregione; il dimostrativo non lo ha |
| Versione dei dati | `campaign.json` letto e firmato con SHA-256, più `source_dataset` se c'è |
| Disponibilità | uno scenario il cui file non si carica resta nell'elenco, spento, con il motivo |
| Anteprima | la mappa politica del file dello scenario, disegnata dal renderer della mappa e inquadrata sulle province che hanno un titolare (dettagli sotto) |

**L'anteprima.** Viene disegnata una volta per scenario e tenuta in memoria per la sessione (`prepare_scenario_preview`, prima del frame del menu,
fuori dal disegno dei componenti). Per disegnarla, la mappa usa per un istante i colori dello scenario, poi tornano quelli
della partita. Non è un'illustrazione: per `demo_1444` mostra l'Italia del file, per `world_1444` il mondo.

**Nessun filtro per periodo o regione.** Con due scenari dello stesso anno non servirebbe. Il catalogo è pronto a riceverne
altri: date, nazioni e territori diversi vengono letti dai loro file e non sono scritti nell'interfaccia.

## 3. Flusso

```
Menu principale ─ Nuova partita ─► Scenari («Nuova partita · scenario», passo 1 di 2)
                                    └─ Scegli la nazione ─► Schermata delle nazioni (lo scenario scelto, la sua mappa)
                                                            ├─ Gioca ─► Partita (start_campaign: il file riletto da capo)
                                                            └─ Indietro ─► Scenari (lo stesso scenario scelto)
Menu principale ─ Scenari ─► la stessa pagina, aperta per consultarla; «Scegli la nazione» porta allo stesso passo 2
```

- **Una sola pagina, due ingressi.** «Nuova partita» e «Scenari» aprono la stessa pagina. «Nuova partita» la intitola come
  primo passo; «Scenari» la apre per consultare. Il brief chiedeva entrambe le voci, e due pagine diverse avrebbero
  duplicato la stessa funzione.
- **Le nazioni appartengono allo scenario scelto.** La schermata delle nazioni si apre sull'indice dello scenario scelto e
  costruisce il catalogo dal suo file.
- **Nessun dato della sessione precedente.** «Gioca» passa da `start_campaign`, che ricarica il file dello scenario in una
  simulazione nuova, senza riusare quella della partita precedente. Il tempo di gioco riparte da zero.
- **Scorciatoia degli script.** Il comando `menu open new_game` porta ancora direttamente alle nazioni dello scenario
  attuale, perché le regressioni delle fasi precedenti lo usano. Il clic su «Nuova partita» passa invece dagli scenari.

## 4. La pagina

È una pagina del menu, come Opzioni o Carica: componenti nativi nella colonna e nel pannello del menu.
- **Elenco.** Una riga per scenario (titolo in IM FELL, data, nazioni, stato), con la selezione in oro. Si sceglie con un
  clic o con le frecce quando una riga ha il focus.
- **Scheda.** Anteprima a sinistra e tabella dei dati a destra; sotto la soglia di 720 unità l'anteprima va sopra la
  tabella. Poi la descrizione del file. La scheda scorre quando la finestra è bassa (1280×720 al 150%).
- **Azioni.** «Indietro» a sinistra e «Scegli la nazione» a destra, sulla stessa riga. «Scegli la nazione» è spento, con
  il motivo, per uno scenario non disponibile o senza nazioni avviabili.

## 5. Che cosa non è cambiato

La schermata delle nazioni (`start_ui.cpp`) è quella di prima, disegnata ancora con il vecchio sistema: la sua scheda
«Scenari» e la scheda «Salvataggi» restano, e anche il caricamento da lì passa ora dalla stessa scansione con la cache.
Rifarla sui componenti non era richiesto dal brief, che chiedeva di mantenere il flusso esistente, e resta una riserva.
