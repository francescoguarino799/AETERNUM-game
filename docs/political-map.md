# Mappa politica: confini dinamici e scheda dello Stato

Fase 2.6. Usa i dati della Fase 2.5 ([history.md](history.md)) senza
modificarli: nessun nuovo censimento, nessuna tabella di Stati o sovrani
nell'interfaccia.

## Separazione

| Livello | Dove | Che cosa fa |
|---|---|---|
| Dati storici | `data/history/1444` → `data/campaigns/world_1444` | entità, sovrani, relazioni, titolari (Fase 2.5) |
| Proprietà territoriale | `world::Campaign` in memoria | titolare di ogni provincia; unica fonte per mappa e scheda |
| Calcolo dei confini | `src/game/political_map.*` | titolari per feature, frontiere, contorni, parti contigue |
| Selezione | `src/game/state_card.*` (`select_state`, `refresh_selection`) | provincia cliccata e titolare corrente |
| Contenuto della scheda | `src/game/state_card.*` (`build_state_card`) | sezioni e righe dalla campagna |
| Presentazione | `src/app/politics_ui.cpp`, `src/render/map_renderer.*` | pannello, evidenziazione, colori |

## Confini

Ogni coppia di province che condivide un lato del disegno
(`game::shared_province_edges`, già usato dalla mappa) è una frontiera
internazionale se i titolari ai due lati differiscono. Una provincia senza
titolare è un lato a sé; due province senza titolare non formano frontiera.

- Confini tra province dello stesso Stato: linea sottile di 1 px (quella già
  disegnata per tutte le province).
- Frontiere internazionali: circa 2 px, rosso scuro, sopra le province.
- Coste: linea scura di 1 px disegnata dopo, distinta dalle frontiere.
- Province senza titolare: tono pergamena (legenda della Fase 2.5).

Isole, arcipelaghi, exclavi e province in più parti non richiedono casi
speciali: una provincia in più parti è una sola feature, un'isola non ha lati
condivisi e quindi nessuna frontiera terrestre, un'enclave è circondata da
frontiere su tutti i lati. `parts_of` conta le parti non contigue di uno Stato
sul grafo di adiacenza del disegno (Venezia: Terraferma, Dalmazia, Albania
veneta, Creta...).

**Cambio di titolare.** `PoliticalMap::set_owner` cambia il titolare nella
campagna in memoria, riesamina solo i segmenti della provincia, aggiorna il
colore della sola provincia nella palette (`MapRenderer::set_province_color`) e
la scheda se mostrava quella provincia. Le geometrie non cambiano. Il risultato
è identico a una ricostruzione completa (test `P07`). Non esistono ancora
guerre, conquiste o trattati: il cambio si fa con lo strumento di sviluppo
(F3 aperto, **Maiusc+clic** su una provincia: passa allo Stato della scheda) o
con lo script (`owner`). Il cambio non viene salvato.

## Selezione e scheda

Clic su una provincia: la scheda dello Stato titolare si apre a destra, sotto
la legenda; la provincia resta evidenziata, il territorio dello Stato è
contornato (linea chiara sulle province, oro sul confine terrestre) senza
cambiare i colori. Un clic su un'altra provincia dello stesso Stato mostra la
stessa scheda; su un altro Stato la aggiorna; su una provincia senza titolare
mostra la provincia e dice che non appartiene a uno Stato. Il clic, la rotella e
il trascinamento fuori dalla scheda funzionano come prima; un clic sulla scheda
non seleziona la mappa sotto. Chiusura: pulsante × o Esc. La telecamera non si
sposta mai.

| Scheda | Contenuto (solo se nei dati) |
|---|---|
| Panoramica | sovrano o capo politico, titolo, anni di carica, certezza; erede (solo per forme ereditarie); capitale, province, territorio, governo, religione, cultura; descrizione; rapporti come stemmi |
| Provincia | titolare e controllo, attribuzione, eserciti, occupazione in corso, assedio (non simulato) |
| Governo | forma di governo, Stato superiore |
| Società | religione, cultura e lingue della corte |
| Diplomazia | rapporti politici |
| Storia | descrizione, esistenza, stato di verifica e confidenza, fonti dell'entità, del sovrano e dell'erede |

Dal redesign dell'interfaccia il pannello è descritto in [interface.md](interface.md).

Valori mancanti: «Non documentato»; dati con confidenza bassa o contesi:
«Dato incerto». Per repubbliche, leghe, confederazioni, ordini e Stati
ecclesiastici la sezione si chiama «Capo politico» e non ha la riga dell'erede.
Il simbolo della scheda è il colore politico dello Stato. Nuove schede
(economia, esercito, diplomazia) si aggiungono come ulteriori `CardTab`.

## Campi storici non disponibili

| Campo richiesto | Stato | Nota |
|---|---|---|
| Erede | struttura aggiunta (`rulers.json` → `heir`, campagna `head.heir`), **nessun dato** | per ora nessun erede: la scheda mostra «Non documentato»; aggiungerlo significa ampliare il censimento dei sovrani (fase successiva) |
| Dinastia | non presente nel modello | alcune forme di governo la citano tra parentesi; non viene dedotta |
| Bandiera, stemma | registro araldico (Fase 2.8, [heraldry.md](heraldry.md)) | simbolo documentato o segnaposto provvisorio; il colore politico resta nella fascia sotto l'intestazione |
| Ritratto | nessuna risorsa | non mostrato |
| Nome abbreviato | non presente | si mostra il tag di gioco |
| Capitale amministrativa distinta | non presente come campo | la nota della capitale («sede del potere») è mostrata quando c'è |
| Titoli completi del sovrano | solo il titolo principale | |
| Successione | non modellata | esclusa da questa fase |

Aggiunti al dataset esportato (già presenti nella Fase 2.5): sovrano strutturato
(`head`: nome, titolo, anni, stato, confidenza, fonti), lingue, varianti del
nome, nota della capitale, date di esistenza.

## Automazione

Comandi di `--editor-script` per la mappa politica: `pick LON LAT` (come un
clic), `expect-state TAG|none`, `tab N`, `close`, `owner PROVINCIA TAG|none`,
`shot FILE.bmp` (screenshot a metà sessione). La verifica visiva della fase è
`artifacts/phase-2.6/sessione_verifica.txt`, eseguita in una sola sessione.

## Nomi degli Stati sulla mappa (Fase 2.7)

`src/game/state_labels.*`, disegnati da `Application::draw_map_labels`
(`src/app/atlas_ui.cpp`) con il carattere della mappa (IM FELL English SC,
maiuscoletto con spaziatura) e il sistema di testo esistente
(`overlay_font_text`, alone chiaro per la leggibilità su ogni colore).

- **Testo:** il nome della nazione nella campagna, senza la parentesi finale
  («Confederazione elvetica (otto cantoni)» → «Confederazione elvetica»); la
  scheda mostra il nome completo.
- **Ancora:** sulla parte contigua più estesa dello Stato, nel centro pesato
  per area delle sue province; se quel punto cade fuori dal territorio (uno
  Stato ad anello, un'enclave altrui) si usa il punto interno della provincia
  dello Stato più vicina. Una seconda etichetta (al massimo tre) solo per una
  parte staccata grande almeno un terzo della principale e 50 000 km²: isole ed
  exclavi minori non ripetono il nome.
- **Dimensione:** proporzionale allo spazio del territorio sullo schermo, quindi
  continua con lo zoom, tra 11 e 30 px; un nome lungo va su due righe quando
  così può essere più grande, mai tagliato. Troppo piccolo per essere letto:
  non viene mostrato e compare avvicinandosi.
- **Densità:** tutte le etichette (Stati, mari, catene, province) passano dallo
  stesso posizionamento a priorità (gli Stati più estesi prima), quindi non si
  sovrappongono; evitano la scheda e la legenda. Sulla mappa politica i nomi
  dei continenti lasciano il posto a quelli degli Stati; i nomi delle capitali
  non coprono mai un'etichetta già posata.
- **Cache:** le ancore (e i segnaposto delle capitali) si ricalcolano solo al
  cambio di modalità o di titolare; a ogni frame si calcolano solo dimensione e
  posizione sullo schermo. Le larghezze dei nomi sono memorizzate.
- **Prestazioni** (1600×900, Intel UHD 770, 300 frame senza vsync, stessa
  vista): mappa politica 2,5–3,4 ms per frame con i nomi, 1,2–1,6 ms con
  `--no-state-labels`; il calcolo delle posizioni costa 0,07 ms per frame
  (test), il resto è il disegno del testo con alone.

## Scheda della nazione (Fase 2.7)

Larga circa un terzo della finestra (400–560 px), in alto a destra; la legenda
politica è passata in basso a sinistra e la bussola lascia il posto alla scheda
quando è aperta. Ordine di lettura:

1. **Intestazione** su una fascia più scura: simbolo dello Stato (Fase 2.8,
   [heraldry.md](heraldry.md)) o segnaposto provvisorio, nome in maiuscoletto da
   30 px (24 px oltre due righe), tipo di entità e forma di governo, che cosa è
   il simbolo e se è verificato, chiusura ×.
2. **Sovrano o capo politico:** nome in evidenza, titolo e anni di carica,
   erede (solo forme ereditarie: «Non documentato» se manca), certezza.
3. **Dati chiave** in colonne: capitale (con la provincia), province (incerte),
   territorio contiguo o numero di parti; sotto, sede del potere e regione.
4. **Schede secondarie**, presenti solo se hanno dati: Governo (forma,
   Stato superiore), Società (religione, cultura, lingue), Diplomazia, Storia
   (la descrizione si legge come paragrafo a tutta larghezza).

La dinastia non esiste nei dati e la Panoramica lo dice («Dinastia: non
registrata nei dati»).
- Il sovrano è un nome, con età, religione e cultura quando sono documentate.
- Sulla mappa politica il suo nome breve compare sotto il nome dello Stato,
  con un tooltip ([rulers.md](rulers.md)). Il contenuto viene da `game::build_state_card` sulla campagna
caricata; `game::find_row` permette ai test di leggerlo.

## Pannello rimosso (Fase 2.7)

Il pannello in basso a sinistra che descriveva la provincia selezionata
(`Application::draw_selection_panel`, alimentato da `MapQuery::describe` e
`game::province_politics`) è stato eliminato con le sue funzioni e i relativi
test. I dati restano nel modello; le segnalazioni della modalità diagnostica
(5) che vi comparivano sono ora nel pannello F3.
