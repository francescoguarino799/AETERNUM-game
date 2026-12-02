# Fase 2.14 — Rifinitura visiva

## 1. Sistema condiviso

I token esistevano già (`assets/ui/theme/tokens.json`): colori con ruolo, tipografia, spazi, misure, raggi, livelli, scala.
La palette del brief coincide con quella del tema. **Non è stata aggiunta una seconda infrastruttura.**
- Le coppie di contrasto nuove sono entrate nel tema ([PHASE_2_14_ACCESSIBILITY.md](PHASE_2_14_ACCESSIBILITY.md) § 3).
- Le durate delle animazioni sono nel codice dei due componenti che le usano (`Context::ease`/`appear`, `button`): sono tre
  valori, e un token per ciascuno sarebbe stato un'infrastruttura in più.

**Gerarchia tipografica**, già nei token e verificata sulle schermate:
- titolo principale: IM FELL, 48;
- titolo di pannello o finestra: IM FELL, 24–32;
- sottotitolo di sezione: Source Sans 3 grassetto, 20, oro;
- etichetta: 14, secondario;
- valore: 16, primario;
- descrizione: 14;
- suggerimento: titolo 14 grassetto e testo 14.

## 2. Schermate rivedute

| Schermata | Che cosa è cambiato |
|---|---|
| Selezione della nazione | rifatta sui componenti (V01–V03); dettaglio sotto |
| Salva | campo completo, focus all'apertura, pulsante largo abbastanza per «Sostituisci…» con l'icona (V04, V05) |
| Carica | la cartella su una riga (V08); fasi del caricamento e «Annulla» (V10) |
| Finestre di conferma | nessuna barra di scorrimento inutile (V06); dissolvenza in apertura (V11) |
| Menu e pausa | suggerimento del focus accanto alle voci (V07); «Riduci animazioni» (V13) |
| Opzioni | sezione Audio |
| Pannello della nazione, Diplomazia | maiuscola nelle etichette (V09) |
| Tutti i pulsanti | hover graduale (V12) |

**Selezione della nazione.**

Uguale a prima:
- la mappa dello scenario;
- le tre schede;
- la ricerca;
- i filtri per regione e territorio;
- l'elenco con stemmi;
- la scheda della nazione con i dati del file;
- i consigliati con il loro criterio;
- «Nazione casuale», «Indietro», «Gioca» / «Carica» e il motivo quando «Gioca» è spento;
- il suggerimento della provincia sotto il cursore;
- trascinamento, rotella, clic sulla mappa;
- i tasti H, Invio, Esc.

Ora sui componenti:
- pannelli (`ui::panel`), schede (`tab_bar`), campo (`text_field`), filtri (`choice`, uno per riga), elenchi
  virtualizzati (`list`), pulsanti, suggerimenti (anche quello della provincia, `cursor_tooltip`);
- tutto in unità logiche della scala unica, con i colori del tema (i dodici colori fissi del vecchio disegno sono stati
  tolti);
- Tab e focus visibile su tutto.

La logica di selezione non è cambiata (`start_select_nation`, `start_play`, `NationCatalog`). Le azioni che cambiano scena
o scenario (Gioca, Indietro, un altro scenario) vengono eseguite dopo il fotogramma, come quando erano chiamate dagli
eventi. I test `StartScreen.*` passano invariati.

## 3. Stati dei componenti

| Componente | normale | hover | premuto | focus | spento | selezionato | in corso | errore |
|---|---|---|---|---|---|---|---|---|
| `button` | sì | graduale (2.14) | sì | anello | sì, motivo | sì (oro) | il chiamante lo spegne con il motivo | — |
| `text_field` | sì | bordo oro chiaro | — | cornice oro, cursore | sì, motivo | fascia di selezione (2.14) | spento durante il salvataggio | cornice rossa e motivo scritto |
| righe di `list` (salvataggi, scenari, nazioni) | sì | superficie chiara | — | anello | sì, motivo | superficie blu e segno d'oro | — | testo rosso e causa |
| `choice`, `toggle`, `tab_bar` | sì | sì | sì | anello | sì, motivo | sì | — | — |
| finestre | velo e cornice | — | — | trattenuto (corretto) | — | — | «in corso» (2.13) con fasi e «Annulla» (2.14) | finestra d'errore con la causa |

Dropdown, Checkbox, Select, Row, Card e Divider non esistono come componenti separati. I loro ruoli li hanno già:
- il menu «Altre» delle schede;
- `toggle`;
- `choice`;
- le righe delle liste;
- `panel`;
- i filetti.

Non è stato aggiunto un componente nuovo solo per avere il nome.

## 4. Prove

- **Schermate.** In `artifacts/phase-2.14/screens/` alle quattro misure ([PHASE_2_14_REPORT.md](PHASE_2_14_REPORT.md) § 13).
- **Audit.** Problemi e stato in [PHASE_2_14_VISUAL_AUDIT.md](PHASE_2_14_VISUAL_AUDIT.md).
