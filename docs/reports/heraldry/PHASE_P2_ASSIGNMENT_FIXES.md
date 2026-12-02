# Priorità 2 — Controllo e correzione delle assegnazioni

## 1. Che cosa è stato controllato

Per ogni nazione, la catena `id della nazione → simbolo → file → ruolo`, con tre metodi:

1. **Controllo automatico** (`aeternum_heraldry check`):
   - ogni file sta in `assets/heraldry/<id>/` del suo record;
   - nessun record per entità sconosciute;
   - dimensioni e SHA-256 uguali al registro;
   - nessuna immagine condivisa senza un motivo.

   Esito: 0 errori.
2. **Regole meccaniche** (`scripts/heraldry/p2_inventory.js`): i candidati delle classi A–G (`PHASE_P2_AUDIT.md`,
   sezione 6).
3. **Esame a vista** dei fogli di contatto, a 240×180 px con nazione, sigla, tipo, classe e fonte
   (`artifacts/phase-p2-national-identity/contact_sheets/sheets/`):
   - grandi potenze;
   - Stati in guerra nel 1444;
   - case regnanti;
   - Italia, Europa, fuori d'Europa.

**Chi ha controllato.** Io, Claude, assistente AI. **Non è una revisione umana** e nessuno stato di revisione è cambiato.

## 2. Esito: nessuna assegnazione errata dimostrata

Nessun simbolo è attribuito alla nazione sbagliata, a uno Stato successore o a un'entità moderna in modo dimostrabile.

**Fallback automatici.** Il gioco non dà mai a una nazione lo stemma di un'altra. `primary_symbol` cerca:
1. il simbolo dello Stato;
2. le armi della casa regnante;
3. dalla Priorità 2, l'emblema originale della nazione stessa.

Mai un record diverso.

**Nessun simbolo modificato o rimosso.** Il brief dice di correggere gli errori **dimostrati** e di non cambiare un
simbolo documentato solo perché non piace. Le regole hanno trovato candidati, non errori: tutti sono stati esaminati,
nessuno lo è risultato.

**Conteggi:**
- assegnazioni errate corrette: **0**;
- simboli sostituiti: **0**;
- simboli mantenuti: **170**.

## 3. I candidati esaminati

### A — assegnazione

| Nazioni | Problema | Esito |
|---|---|---|
| `unione_kalmar`, `svezia`, `norvegia` | lo stesso elemento Wikidata Q62623 (Unione di Kalmar) | **non è un errore del simbolo.** Svezia e Norvegia hanno ciascuna le proprie armi (Gelre per la Svezia, il leone di Haakon per la Norvegia); l'Unione non ha simbolo storico. È l'identificativo esterno a essere condiviso: avvertenza `heraldry.shared_external_id` lasciata aperta, da correggere nel dataset storico (fuori dal sistema degli emblemi) |
| `mantova` | armi personali del marchese tra i simboli | **corretto così**: hanno ruolo `ruler`, non sono il simbolo principale (la bandiera dei Gonzaga lo è) |
| 24 nazioni | simbolo principale della casa regnante | **dichiarato**: la didascalia dice «Arme della casa regnante», mai «dello Stato» |

### B — periodo

| Nazione | Simbolo | Che cosa dice il registro | Esito |
|---|---|---|---|
| `kastrioti` | bandiera rossa con aquila nera (principale) | descritta da Marin Barleti, biografo del XVI secolo | **mantenuto, problema aperto**: la fonte è postuma; nessuna fonte del 1444 trovata. Classe D. Da ricercare |
| `tlaxcala` | vessilloide del *Lienzo de Tlaxcala* (principale) | documento del XVI secolo | **mantenuto, problema aperto**: tradizione precoloniale documentata da un codice posteriore. Da ricercare |
| `triplice_alleanza` | glifi del *Codice Mendoza* (circa 1541) | idem | idem |
| `danimarca` | Dannebrog | ufficiale dal 1625, in uso nel medioevo secondo la tradizione | **mantenuto**: l'uso medievale è attestato (sigilli e insegne del XIV secolo); il 1625 è l'ufficializzazione |
| `scozia` | leone rampante | l'infobox data il file 1565–1603, ma descrive le armi antiche | **mantenuto**: il leone rampante è attestato dal XIII secolo; la data è del disegno |
| `sacro_romano_impero` | vessillo imperiale (non principale) | «1400 (1430) – 1806» | **corretto così**: il periodo comprende il 1444 |
| `baviera_monaco` | insegna | «prima del 1507» | **corretto così**: comprende il 1444 |
| `palatinato` | bandiera (non principale) | «fino al 1776, senza data d'inizio» | **mantenuto, dubbio dichiarato**: le armi elettorali, principali, coprono il 1356–1803 |
| `piombino` | bandiera degli Appiani | «fino al 1628» | **corretto così**: gli Appiani sono signori di Piombino dal 1399 |
| `strasburgo` | armi della città | da un'opera del 1878 | **mantenuto**: la banda rossa in campo d'argento è attestata nel medioevo; l'opera è la fonte secondaria |
| `rimini` | armi dei Malatesta | cita studi del 1835 e del 1994 | **corretto così**: sono fonti secondarie su armi medievali |
| `qara_qoyunlu` | bandiera | ricostruzione di uno storico (1937) | **mantenuto, dubbio dichiarato**: classe D, «ricostruzione di uno storico» nel periodo |
| `vijayanagara` | varaha | disegno da un volume del 1936 | **corretto così**: il varaha è l'insegna di monete e concessioni dei re |

### D — duplicati

| Coppia | Esito |
|---|---|
| `austria` = `austria_anteriore` | **mantenuta**: l'Austria anteriore portava le armi asburgiche. Avvertenza aperta |
| `bizantino` = `morea` | **mantenuta**: il despotato era dei Paleologi. Avvertenza aperta |

### C — fonte insufficiente (69 simboli principali di classe D)

**Nessuna rimozione.** Sono immagini con una licenza libera e un'origine, ma con la sola descrizione del file come fonte.
Restano con classe D e `pending_review`: sono il primo materiale della revisione umana (blocco 3).

### G — qualità (86 avvertenze)

Riguardano il bordo, chiaro o scuro, e le aree trasparenti delle bandiere, cioè come staccano dal fondo:
- il gioco mette una cornice alle bandiere;
- la piastrina di pergamena va sotto emblemi e sigilli.

Nessuna immagine è illeggibile. Le due di qualità bassa dichiarate dalla 2.12.2 restano: sono documenti d'epoca
(`mann`, `serbia`).

### E — errori tecnici

Nessuno: 300 immagini caricate come texture nel gioco, 0 fallite (`PHASE_P2_VISUAL_QA.md`).

## 4. Che cosa è cambiato nel sistema delle assegnazioni

Nessuna assegnazione storica è cambiata. Sono cambiate le regole del sistema:

| Modifica | File |
|---|---|
| un simbolo storico viene sempre prima di un emblema originale, anche se è solo della casa regnante | `src/heraldry/heraldry.cpp` (`primary_symbol`) |
| l'emblema originale ha regole proprie, controllate: tipo `ai_original`, stato `NON_VERIFICATO`, nessuna fonte storica, ruolo dello Stato, insegna `original_banner` solo per lui, avvertenza se sta accanto a un simbolo storico | `src/heraldry/heraldry.cpp` (`heraldry.original`) |
| una nazione senza alcun emblema è un'avvertenza (`heraldry.no_emblem`) | idem |
| le decisioni umane sugli originali sono applicate dopo che sono disegnati | `scripts/heraldry/build.js` |
