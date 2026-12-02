# Fase 2.12.1 — bandiere e insegne delle nazioni

Lavoro del 30 novembre 2026. Inventario riproducibile in `data/heraldry/flag_inventory.{json,csv,md}`: una riga per
ciascuna delle 300 nazioni della campagna. Lo scrive `scripts/heraldry/review_inventory.js` a ogni esecuzione, dal
registro (`data/heraldry/heraldry.json`).

## 1. Che cosa è una «bandiera» nel 1444

Nel 1444 pochi Stati hanno una bandiera nel senso moderno. Quasi sempre si usano invece:
- le armi del sovrano dipinte su un drappo;
- insegne di battaglia;
- vessilli di città, di ordini religiosi o di case regnanti.

Per gli Stati lontani dall'Europa latina si hanno spesso solo le bandiere che le carte nautiche occidentali attribuiscono
loro.

Fino alla 2.12 il registro conosceva solo il tipo `flag`, e il pannello mostrava «Bandiera dello Stato» per tutte le 67
immagini. Dalla 2.12.1 ogni bandiera dichiara il **tipo d'insegna**:
- il tipo sta in `data/heraldry/insignia.json`, con il motivo;
- `build.js` lo copia nel registro (`symbol.insignia`, `symbol.insignia_note`) e rifiuta una bandiera senza tipo;
- `aeternum_heraldry check` rifiuta un tipo sconosciuto o incoerente (uno stendardo su uno stemma);
- il pannello lo usa nella didascalia e nella riga «Tipo d'insegna».

| Tipo (`insignia`) | Nel gioco | Immagini | Esempi |
|---|---|---:|---|
| `state_flag` | bandiera dello Stato | 8 | Genova (croce di San Giorgio), Danimarca (Dannebrog), Ragusa |
| `communal_flag` | insegna del Comune | 3 | Firenze, Siena, Lucca |
| `war_flag` | bandiera di guerra | 1 | Venezia (gonfalone di San Marco, variante di guerra) |
| `trade_flag` | bandiera commerciale | 1 | Ayutthaya |
| `pennant` | pennone | 1 | Lega anseatica |
| `royal_banner` | stendardo del sovrano | 24 | Inghilterra, Castiglia, Aragona, Boemia, Sacro Romano Impero |
| `dynastic_banner` | insegna della casa regnante | 2 | Appiani di Piombino, Giray di Crimea |
| `battle_banner` | insegna di battaglia | 7 | Lituania, Masovia, Pomerania e Varmia a Grunwald; Kazan; Kashmir; Castriota |
| `ecclesiastical_banner` | insegna ecclesiastica o di un Ordine | 4 | Treviri, Magonza, Utrecht, Cavalieri di Rodi |
| `chart_flag` | bandiera attribuita dalle carte nautiche | 14 | Impero ottomano, Mamelucchi, Hafsidi, Delhi, Bengala, Georgia |
| `reconstructed_flag` | bandiera ricostruita | 2 | Moldavia (dal sigillo), Qara Qoyunlu (da uno studio moderno) |

Stemmi, sigilli ed emblemi hanno il tipo del loro genere: `arms`, `seal`, `emblem`.

La classificazione è dell'assistente, ricavata dal periodo e dalla descrizione che ogni simbolo già registra. Non è una
verifica: una persona può correggere ogni riga del file. Casi dubbi, segnalati nel campo `why`:
- **Mantova**: i colori della casa che governa, dati dal file come bandiera del marchesato.
- **Bretagna**: la *Kroaz Du* era un'insegna di guerra prima di diventare bandiera.
- **Danimarca**: il Dannebrog era in origine un'insegna del re in guerra.

## 2. Copertura, in tre misure separate

Ogni misura conta le **nazioni**, non le immagini: una nazione con cinque stemmi e nessuna bandiera non ha bandiera.

| Misura | Nazioni su 300 |
|---|---:|
| **A. Copertura storica**: bandiera o insegna su drappo documentata (classe A o B) | **25** |
| — bandiera vera e propria (dello Stato, del Comune, di guerra, commerciale, pennone) documentata | 5 |
| — altra insegna su drappo documentata | 20 |
| Bandiera vera e propria, qualsiasi classe | 14 |
| Altra insegna su drappo, qualsiasi classe | 52 |
| Stemma | 73 |
| Stemma, ma nessuna bandiera né insegna su drappo | 49 |
| Solo simboli della casa regnante | 21 |
| Più di un simbolo | 28 |
| **B. Copertura visiva**: un simbolo documentato mostrato nel gioco | **130** |
| **B. Copertura visiva**: l'insegna provvisoria mostrata nel gioco | **170** |
| **B. Nazioni che non mostrano nulla** | **0** |
| **C. Nazioni che richiedono l'insegna provvisoria** | **170** |

La copertura visiva è quindi completa: 300 su 300, senza inventare bandiere. La copertura storica delle bandiere vere e
proprie resta bassa (5 nazioni), e corrisponde a quanto le fonti permettono di dire per il 1444.

### Campi dell'inventario

Ogni riga di `flag_inventory.csv` contiene:
- identificativo, sigla, nazione, regione, priorità, in guerra nel 1444;
- bandiera (percorso, tipo, stato, classe);
- altra insegna su drappo (percorso, tipo, stato, classe);
- stemma (percorso e ruolo) e altri simboli;
- tipo del simbolo principale e suo ruolo;
- fonte (titolo e URL), datazione, licenza, classe documentaria;
- revisione umana;
- che cosa mostra il gioco.

Gli stati di una bandiera sono:
- «verificata da una persona»: nessuna finora;
- «candidata»;
- «provvisoria»: nessun simbolo, il gioco mostra l'insegna provvisoria;
- «mancante»: la nazione ha altri simboli ma non quel tipo.

Nessun campo vuoto nasconde un'assenza: un'assenza è scritta «assente».

## 3. L'insegna provvisoria

### Che cos'è

Una nazione senza simbolo documentato, o il cui file non si carica, mostra l'**insegna provvisoria**
(`game::provisional_mark`, `src/game/emblems.{hpp,cpp}`): il suo colore della mappa politica in un campo 3:2,
incorniciato da un tratteggio di due inchiostri, uno chiaro e uno scuro.

### Perché non si confonde con un simbolo storico

- Nessuna immagine del registro ha quella cornice: le due bandiere rosse unite (Ayutthaya, Kashmir) non sono tratteggiate.
  Il foglio `artifacts/phase-2.12.1/heraldry/sheets/flags_light_dark.png` le mostra tutte.
- È disegnata dal codice e non è mai scritta su disco né registrata come asset.
- La didascalia del pannello dice «Simbolo non documentato · segnaposto provvisorio».
- La scheda «Simbolo» dice «mancante: segnaposto provvisorio, non è un simbolo storico».
- Sul nuovo gioco la scritta sotto è «simbolo provvisorio».

### Dove compare

Un'unica funzione dell'applicazione (`Application::state_mark`) dà a ogni punto dell'interfaccia il simbolo documentato
oppure l'insegna provvisoria. Prima, a seconda del punto, c'era un riquadro tratteggiato vuoto, un colore pieno non
dichiarato o niente.

| Punto | Prima | Dalla 2.12.1 |
|---|---|---|
| barra superiore | riquadro tratteggiato vuoto | insegna provvisoria |
| nuovo gioco: elenco e scheda | riquadro tratteggiato vuoto, «simbolo provvisorio» | insegna provvisoria, «simbolo provvisorio» |
| pannello della nazione, intestazione | niente | insegna provvisoria |
| pannello della provincia, intestazione del titolare | niente | insegna provvisoria |
| enciclopedia del menu | riquadro vuoto | insegna provvisoria |
| colonna delle guerre | colore pieno | insegna provvisoria |
| relazioni del pannello | colore pieno | insegna provvisoria |
| stendardo 2D degli eserciti | colore pieno | insegna provvisoria |
| stendardo 3D delle miniature | drappo del colore | insegna provvisoria; drappo del colore solo con gli stemmi spenti (tasto C) |
| mappa, sopra il nome dello Stato | niente | niente, voluto: la mappa stessa è del colore dello Stato |

### Controlli

- Lo script `heraldry inventory` del gioco conta, per ogni nazione, il simbolo caricato o l'insegna provvisoria. Fallisce
  se una nazione non mostra nulla o se un simbolo non si carica.
- Il test `HeraldrySymbols.TheProvisionalMarkIsTheMapColourInADashedFrame` controlla i pixel dell'insegna.

## 4. Ricerca delle bandiere mancanti

| Passo | Esito |
|---|---|
| Registro e immagini già presenti | 170 nazioni senza simbolo. Tutte già cercate nella 2.10 (infobox, Commons, Flags Repository): 101 con candidati scartati e motivati, 69 senza nulla di isolabile |
| Flags Repository | 21 nazioni senza simbolo vi hanno voci. Quelle che coprono il 1444 sono state esaminate nella 2.10: i file sono di periodi successivi o ricostruzioni senza fonte d'epoca (§ 4.1) |
| Archivi, Stati in guerra nel 1444 in Europa | Zurigo e Confederazione elvetica: la cronaca di Diebold Schilling (Bern, Burgerbibliothek, Mss.h.h.I.2, 1478–1483, CC0) dipinge la battaglia di St. Jakob an der Birs (1444). **Candidato documentato, non integrato** (§ 4.2) |
| Diritti delle cronache svizzere su e-codices | letti manifesto per manifesto (`artifacts/phase-2.12.1/sources/e-codices_rights/`): Schilling voll. 1–3 e Silbereisen (1572–1576) CC0; il manifesto della cronaca di Tschachtlan (`zbz-A0120`) non è stato restituito |

**Nuove immagini integrate: 0.** Nuovi candidati scartati con motivo: 2 (Confederazione elvetica, Zurigo), entrambi
segnalati come «candidato per una persona».

### 4.1 Esclusioni della 2.10 ricontrollate

Le esclusioni restano valide. Alcuni esempi:
- **Slesia**: XVI–XVII secolo.
- **Mali**: possibile bandiera del XVII secolo e ricostruzioni senza fonte.
- **Kongo**: Afonso I, dopo il 1509.
- **Adal**: insegne degli anni 1530.
- **Ternate**: dal 1486.
- **Gujarat, Kotte, Hormuz**: ricostruzioni senza fonte d'epoca.

Nessuna si avvicina al 1444.

### 4.2 Il vessillo di St. Jakob an der Birs

- **Fonte**: pagina 231, canvas 236 del manifesto; regione IIIF 2980,700,700,560.
- **La scena**: Armagnacchi (azzurro gigliato) e Austria (rosso-bianco-rosso) attaccano i Confederati nel lebbrosario.
  Sopra il muro dei difensori c'è un vessillo rosso con croce bianca passante e coda.
- **Perché non è integrato**:
  - **Tecnico**: il contorno a inchiostro misura circa 150 di luminanza, il drappo 123–147. Il ritaglio lungo il
    contorno non lo distingue dalla carta e dal cielo, e quattro prove sono uscite dal bordo. Ridisegnarlo
    produrrebbe un'immagine nuova, non quella del documento.
  - **Storico**: le decisioni della 2.10 datano la croce bianca come segno di campo dei Confederati intorno al 1470.
    Una cronaca degli anni 1480 può attribuire al 1444 il segno del suo tempo. Inoltre nel 1444 la Confederazione non
    ha un simbolo comune.
- **Prove** in `artifacts/phase-2.12.1/sources/bbb_Schilling_Mss_hh_I2/`.

## 5. Qualità delle immagini

`scripts/heraldry/image_quality.js` decodifica ogni immagine con il decodificatore del gioco (`aeternum_heraldry decode`) e
scrive `data/heraldry/image_quality.{json,md}`. `scripts/heraldry/flag_sheet.ps1` disegna tutte le bandiere come le mostra
il gioco: riquadro 3:2, proporzioni intatte e cornice di 1 px, a 36×26 e 72×48, su fondo chiaro e scuro.

| Controllo | Esito |
|---|---|
| Dimensioni del file contro il registro | 159 su 159 uguali |
| Proporzioni dell'originale su Commons contro la miniatura | uguali entro il 2 %, tranne il pennone anseatico (15,1 contro 14,7: l'altezza di 33 px arrotondata a 34 da Commons, non una deformazione) |
| Orientamento | nessuna bandiera più alta che larga |
| Deformazioni | nessuna: il gioco adatta l'immagine al riquadro conservandone le proporzioni (`heraldry::fit_image`, test H06) |
| Trasparenza | 23 bandiere: sono le forme dei drappi medievali (code di rondine, gonfaloni, pennoni), non margini |
| Margini trasparenti larghi | 5 immagini (elenco in `image_quality.json`) |
| Bordo quasi bianco o quasi nero | 18 e 44 immagini. Il gioco disegna la cornice intorno alle bandiere, e gli stemmi hanno il proprio contorno; il foglio su fondo chiaro e scuro non mostra bandiere che spariscono |
| Leggibilità a 36×26 | illeggibile il pennone anseatico (500×34): diventa una linea. Non viene deformato per riempire il riquadro (riserva) |
| Contrasto | debole lo stendardo merinide (chiaro su chiaro); la cornice lo separa dal fondo |
| Anteprima e texture nel gioco | stesso file e stesso decodificatore; le immagini del gioco nella § 4 del rapporto |
