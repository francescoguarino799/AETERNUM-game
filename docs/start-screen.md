# Schermata di selezione della partita

«Nuova Partita» nel menu principale apre questa schermata (scena
`Scene::Start`). Sostituisce la vecchia pagina del menu: si sceglie uno
scenario, una nazione o un salvataggio sulla mappa vera dello scenario e si
avvia la partita con lo stesso `start_campaign()` / `load_game()` di prima.
Non esiste un secondo percorso di inizializzazione.

Codice: `src/game/start_screen.{hpp,cpp}` (catalogo, filtri, criteri: senza
SDL né OpenGL, coperto da `tests/test_start_screen.cpp`) e
`src/app/start_ui.cpp` (disegno e input). Regole: `data/rules/start_screen.json`.

## Disposizione

| Zona | Contenuto |
|---|---|
| Barra in alto | aiuto (trascina, rotella, clic), titolo dello scenario (da `start_screen.json`, altrimenti il nome della campagna), comandi della mappa: Politica, Fisica, Nomi, Stemmi, Vista iniziale |
| Pannello sinistro | schede **Scenari**, **Nazioni**, **Salvataggi**; nella scheda Nazioni: campo di ricerca, filtri per regione e territorio, elenco completo |
| Centro | la mappa dello scenario: zoom con la rotella, trascinamento, clic per scegliere lo Stato che tiene la provincia, evidenziazione del suo territorio, nomi e stemmi come nella partita, suggerimento al passaggio del mouse |
| Pannello destro | scheda della nazione scelta, solo con dati dello scenario: simbolo con lo stato di verifica, capitale, capo politico, anni di regno, governo, data, province, religione, cultura, stato dei dati (bozza/certezza tradotta in alta/media/bassa), nota del dataset; per un salvataggio: data, nazione, scenario, nota |
| Barra in basso | nazioni consigliate (con il criterio scritto accanto), **Nazione casuale**, **Indietro**, **Gioca** / **Carica**, riga dei messaggi |

Verificata a 1600×900, 1366×768 e 1920×1080
(`artifacts/start-screen/08_1366x768.png`, `09_1920x1080.png`). A 1366×768 i
testi del pannello destro sono piccoli ma leggibili.

## Nazioni

Il catalogo (`NationCatalog::build`) contiene **tutte** le nazioni dello
scenario, nell'ordine alfabetico del nome. Per `world_1444`:

| | nazioni |
|---|---:|
| Nello scenario | 300 |
| Avviabili | 259 |
| Senza territorio (non avviabili) | 41 |
| Senza capitale documentata | 95 |
| Senza sovrano documentato | 188 |
| Senza simbolo | 189 |

Regola di avvio (`can_start_with`): serve almeno una provincia posseduta
nello scenario. Le nazioni senza territorio restano nell'elenco con la scritta
«senza territorio: non avviabile»; «Gioca» le rifiuta e la riga dei messaggi
dice perché (per esempio «Marchesato di Saluzzo: nessuna provincia nello
scenario: non esiste un territorio da cui iniziare»). Nessun dato viene
inventato per renderle giocabili.

L'elenco è virtualizzato: si disegnano solo le righe visibili; la rotella
scorre l'elenco quando il mouse è sopra di esso.

### Ricerca e filtri

- Ricerca per nome e sigla, senza distinzione fra maiuscole e accenti
  (`fold_for_search`: Latino-1 e Latino esteso A, con Æ→ae, Œ→oe, ß→ss).
  Il dataset non contiene varianti del nome, quindi non si cercano.
- Regione: le 7 macroregioni dello scenario (Europa 142 nazioni, Africa,
  Asia, America settentrionale, Mesoamerica, America meridionale, Oceania).
- Territorio: «con e senza territorio», «con territorio», «senza territorio»
  (ogni clic sul filtro passa al successivo; così per la regione).
- **Invio** nel campo di ricerca sceglie la prima riga; fuori dal campo avvia
  la partita. **Esc** lascia il campo, poi torna al menu. **H** rimette la vista
  iniziale.

### Consigliate

`recommended_nations`: nazioni avviabili con almeno `min_provinces` province
(5) e un simbolo principale dello Stato con stato `VERIFICATO_STORICAMENTE`
o `RICOSTRUZIONE_DOCUMENTATA`, dalla più grande; le prime `count` (8). Il
criterio è scritto sulla barra e si cambia solo in `start_screen.json`.

### Nazione casuale

`random_nation(catalogo, seme)`: fra le avviabili, con splitmix64; il seme
parte da 1444 e cresce a ogni pressione, quindi la sequenza è riproducibile.

## Avvio

- Scegliere uno scenario lo carica con `world::load_scenario` +
  `validate_scenario` in un'anteprima (la partita in corso non viene toccata)
  e mostra la sua mappa. Uno scenario bloccato lascia l'anteprima precedente e
  scrive il motivo.
- La scelta vive in `game::CountrySelection` (`src/game/country_selection.hpp`):
  nazione **evidenziata** (clic sulla mappa, elenco, frecce su/giù) e nazione
  **confermata** (solo con **Gioca**), più id, versione dei dati, impronta e
  data dello scenario.
- **Gioca** conferma e chiama `start_campaign(&selezione)`. Dopo il caricamento
  `check_launch` ricontrolla: scenario ancora caricabile, stesso id, stessa
  versione, stessa impronta, nazione esistente e avviabile. Poi la nazione
  passa a `sim::start_scenario` come `Setup::player`. Se qualcosa fallisce la
  partita di prima resta com'era e la schermata riappare con il motivo.
- **Carica** (scheda Salvataggi) chiama `load_game()`.
- **Esc** toglie prima l'evidenziazione; un secondo **Esc** (o **Indietro**)
  torna al menu principale e rimette la campagna di prima. **H** o «Vista
  iniziale» rimettono l'inquadratura.

### Classi di provincia sulla mappa

`classify_pick` distingue: provincia di uno Stato (selezionabile se avviabile),
provincia senza titolare, provincia **fuori dallo scenario** (grigio
`kOutsideScenario`, non selezionabile: lo scenario non la descrive), acque,
nulla. Per uno scenario regionale (`italia_1492`, 50 province) la vista si
inquadra sulle province definite e una fascia lo dice in alto.

### Scheda della nazione

`nation_card` produce cinque blocchi: Politica, Territorio (province, superficie
sulla mappa, territori principali, parti staccate, enclavi), Forze armate,
Economia, Diplomazia. Solo dati dello scenario; ciò che manca è scritto «Non
disponibile» in grigio. Eserciti e tesoro non definiti dallo scenario sono
dichiarati come creati dalle regole all'avvio. L'elenco si ordina per nome o per
territorio (numero di province).

## Rapporto delle nazioni incomplete

[reports/start-screen/nazioni_incomplete_world_1444.md](reports/start-screen/nazioni_incomplete_world_1444.md),
generato dal gioco (`incomplete_nations_report`) con il comando di script
`start report FILE`. Elenca, per ogni nazione, i dati mancanti (territorio,
capitale, sovrano, simbolo) senza correggerli.

## Comandi di script

Con `--editor-script` ([editor.md](editor.md)), dopo `menu open new_game`:
`start click|move|wheel X Y` (coordinate della finestra, eventi veri
attraverso `handle()`), `start pick LON LAT` (clic sulla mappa),
`start type TESTO`, `start clear`, `start tab N` (0 scenari, 1 nazioni,
2 salvataggi), `start list N`, `start recommended N`, `start random`,
`start save N`, `start play`, `start report FILE`, `start status` (stampa
scena, scenario, conteggi, righe, ricerca, nazione scelta, giocatore, zoom,
messaggio). Dalla 4.7: `start drag X0 Y0 X1 Y1`, `start key
up|down|escape|enter|h`, `start sort name|territory`, `start expect
chosen|confirmed|scene|player|notice VALORE` (`expect` e `status` valgono anche
fuori dalla schermata; sessione `artifacts/phase-4.7/scripts/s47_selection.txt`).
Sessione completa della 2.13: `artifacts/start-screen/sessione_selezione.txt`
con il suo registro e le schermate.

## Limiti

- Gli scenari sono quelli di `data/campaigns/`: oggi `world_1444`,
  `demo_1444` e `italia_1492` (dalla 4.6).
- Il pannello mostra solo campi presenti nello scenario: per 188 nazioni il
  capo politico manca e viene scritto «non documentato».
- Non c'è un pulsante Opzioni: porterebbe fuori dalla schermata.
