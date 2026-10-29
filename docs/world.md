# Mappa provinciale del mondo

Dalla Fase 2.2 ogni terra del pianeta appartiene a una provincia del gioco:
geometrie reali del modello dati (id stabile, provenienza, stato di revisione,
adiacenze), selezionabili e modificabili con l'editor. **Sono province
provvisorie su confini moderni**: la ricostruzione storica del 1444 procederà
regione per regione.

## 1. Perché i confini erano sbagliati

Analisi del sistema precedente (Fasi 2–2.1), controllo per controllo:

| Controllo | Esito |
|---|---|
| Ordine lon/lat, sistema di riferimento | corretto: GeoJSON RFC 7946 in WGS84, ordine lon, lat; conversione UTM verificata con valori noti (Fase 2.2, ISTAT) |
| Inversione degli assi, conversione al motore | corretta: proiezione equirettangolare, test di andata e ritorno della camera |
| Semplificazione | nessuna: le geometrie sono usate alla scala 1:10m |
| Triangolazione, fori, multipart | corrette (earcut, test con fori e isole) |
| Antimeridiano | poligoni divisi a ±180° (test dedicati) |
| Precisione numerica | **difetto trovato**: scrivendo a 7 decimali due vertici a 5 cm si fondevano e lasciavano una punta di larghezza nulla (regione ARMM, Filippine). Ora ogni geometria generata è portata sulla griglia del file prima della validazione (`snap_to_file_grid`): ciò che si valida è ciò che si salva |
| Anelli che toccano sé stessi | **difetto trovato** nei dati sorgente (Goiás, che avvolge il Distretto Federale; Sri Lanka): ora divisi in anelli semplici e fori (`split_pinches`) |
| **Generazione procedurale** | **causa principale**: le province pilota erano celle di Voronoi intorno a semi scelti a mano. Il Voronoi taglia montagne e valli con rette, ignora fiumi e confini reali, assegna le isole al seme più vicino (l'Elba alla Corsica, le Pontine divise) e produce cunei (Venezia) |
| Estensione della regione pilota | **causa secondaria**: un contorno disegnato a mano tagliava Svizzera, Austria e Slovenia; terre svizzere e slovene finivano in province italiane |

Correzioni: le province non sono più celle di Voronoi ma **unità amministrative
reali** (§2); l'estensione del pilota è l'unione delle sue province; i
problemi geometrici sono riparati in modo verificabile e coperti da test
(`tests/test_world.cpp`). Il generatore Voronoi resta solo per bozze di set
che lo dichiarano.

## 2. Metodo

Fonte: **Natural Earth 5.1.2, `ne_10m_admin_1_states_provinces`** (pubblico
dominio, verificato con l'hash git del tag; 4 596 unità di primo livello di
251 paesi e territori). Le unità seguono coste, fiumi e spartiacque dove li
seguono i confini moderni e sono coerenti fra paesi vicini (vertici condivisi).

```
aeternum_provinces generate --set mondo          # regole automatiche (set.json)
aeternum_provinces generate --set italia_pilota  # tabella di assegnazione esplicita
```

Due modi di costruire un set (`generation.method: "admin_units"`):

- **assegnazione esplicita** (`italia_pilota`): ogni provincia storica di gioco è
  l'unione di unità scelte a mano (per esempio Savoia = Savoie + Haute-Savoie,
  Monferrato = Asti + Alessandria, Val di Noto = Catania + Siracusa + Ragusa).
  Tabella in `set.json`, motivazioni e incertezze nei claim di provenienza.
- **regole** (`mondo`), soglie in `set.json`:
  1. un paese sotto **3 000 km²** è una provincia (Malta, Andorra, Singapore…);
  2. un paese con unità molto piccole (mediana < 3 000 km²) è raggruppato per
     **regione amministrativa** se le regioni hanno mediana fra 1 000 e
     40 000 km² (Regno Unito, Slovenia, Kosovo, Ungheria, Lettonia, Irlanda, Filippine, Capo Verde,
     Belgio, Bosnia, Azerbaigian, Sri Lanka, Taiwan, Bhutan…);
  3. un'unità sotto **1 000 km²** si unisce alla vicina dello stesso paese con il
     confine condiviso più lungo (Berlino al Brandeburgo, Basilea Città a
     Basilea Campagna); un isolotto isolato alla provincia più vicina dello
     stesso paese entro 100 km;
  4. tutto il resto: un'unità, una provincia.
  `country_mode` permette eccezioni esplicite per paese.
- **terre senza unità**: isolotti presenti in `ne_10m_minor_islands` ma non in
  admin-1 e schegge dove le due coste di Natural Earth differiscono vanno
  all'unità più vicina entro 100 km (misura sui vertici); il resto resta
  scoperto e viene riportato.

Le province grandissime e poco popolate (Sacha-Jacuzia, Nunavut, Australia
Occidentale, Antartide) **non sono divise**: dividerle senza dati sarebbe di
nuovo una partizione arbitraria. Restano così finché una fonte storica o una
scelta di gioco documentata non le suddivide.

**Id stabili.** L'id nasce una volta dal paese e dal nome dell'unità
(`fra_savoie`, `gbr_scotland`) e da allora è legato all'elenco di unità
(`source_refs[].locator = "units=..."`): rigenerando, la provincia con le
stesse unità mantiene l'id anche se cambia il nome. Una provincia automatica
che le regole non producono più viene **dismessa** con i successori (Fase 2.1),
mai cancellata in silenzio. Province manuali, in revisione o verificate non
vengono mai rigenerate (per un set che cambia metodo serve `--include-manual`,
che comunque non tocca `in_review` e `verified`).

**Regioni.** Nel set mondo la regione di una provincia è il **paese moderno**,
scritto in `set.json` dal comando `generate` con il suffisso «(moderno)»: serve a
raggruppare le province sulla mappa (confini più marcati) ed è dichiaratamente
un riferimento contemporaneo, non uno Stato del 1444.

**Stato.** Tutte le province del mondo sono `draft`, `automatic`,
`modern_reference`. Nessuna è una ricostruzione storica.

## 3. Copertura (23/10/2026)

`aeternum_provinces coverage-report` scrive `build/reports/provinces/world_coverage.md`
(totali, per continente, per paese, terre scoperte con coordinate, fonti e
licenze). Copia di questa versione: [reports/world-coverage-2026-10-23.md](reports/world-coverage-2026-10-23.md).

La terra di riferimento è Natural Earth 1:10m (land + minor islands); il mare
non è mai contato come terra mancante. Le zone marittime non esistono ancora:
il modello le accetta (`kind: "sea"`), i nomi di mari e oceani sulla mappa vengono
dai poligoni marini di Natural Earth ([editor.md §9](editor.md)).

## 4. Aspetto della mappa

Riferimento visivo: [references/aeternum-world-map-reference.png](references/aeternum-world-map-reference.png).
Ripresi: oceani petrolio scuro con lievi variazioni, terre color pergamena con
grana (generata nello shader, nessuna texture esterna), colori territoriali
attenuati da atlante (vicini sempre diversi), confini provinciali sottili e
confini fra gruppi più marcati, rilievi tratteggiati (catene montuose di
Natural Earth), reticolo ogni 15°, etichette serif di continenti, oceani, mari,
catene e province con priorità e senza sovrapposizioni, cornice, rosa dei venti,
barra superiore con data e controlli del tempo.

Non ripresi, perché il riferimento è un'illustrazione: confini e nomi di Stati
del 1444 (non ancora ricostruiti), cifre di risorse (non esiste ancora
un'economia nel motore C++), decorazioni figurative.

| Elemento | Dati |
|---|---|
| Colori in modalità Province | tavolozza di 14 inchiostri, colorazione golosa del grafo dei vicini (`game::atlas_colors`) |
| Confini marcati | Province: fra regioni (paesi moderni, regioni del pilota). Politica: fra proprietari della campagna |
| Etichette | `world.aegeo` (formato 4): nomi di Natural Earth in italiano; due correzioni documentate in `data/geo/label_overrides.json` |
| Font | IM FELL English e IM FELL English SC di Igino Marini, SIL Open Font License 1.1 (`assets/fonts/`, vedi THIRD_PARTY.md) |
| Data | calendario e velocità del prototipo (gregoriano prolettico, 5 velocità, in pausa all'avvio) |

Tasti: Spazio pausa, PagSu/PagGiù velocità (o i pulsanti in alto a destra),
F3 dati tecnici, 1–4 modalità di mappa, E editor.

## 5. Limiti

- Confini moderni: utili come geografia, non come storia. Nessuna provincia
  è verificata da una persona; la licenza di Natural Earth attende
  l'approvazione di un maintainer.
- Densità diversa per paese secondo l'ordinamento amministrativo moderno
  (molte province in Turchia o Thailandia, poche in Australia).
- Nomi delle unità come in Natural Earth (talvolta in inglese o con refusi
  della fonte, per esempio «Seien-et-Marne» nell'id `fra_seien_et_marne`).
- Le province enormi restano tali (§2).
- Nessuna zona marittima; i collegamenti fra isole del mondo non sono dichiarati
  (solo i due stretti del pilota).
- Le adiacenze del set mondo vengono dai bordi condivisi (`adjacency:
  shared_edges`): senza campionamento non si cercano stretti candidati. Il
  grafo di adiacenza completo e il validatore topologico avanzato sono la Fase 2.3.
