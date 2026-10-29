# Chi governa nel 1444

AETERNUM non mostra volti. Il governante di uno Stato è un nome:
- sulla mappa, sotto il nome dello Stato;
- nel pannello nazionale;
- in un tooltip con nome completo, carica, età, religione e cultura.

Si mostra solo ciò che è documentato. Un dato che non si conosce è scritto «non
documentato» e non viene mai stimato.

## Perché c'erano governanti fittizi

- Il dataset storico (`data/history/1444`) documentava il capo di 112 delle
  300 entità politiche. Per le altre 188 il gioco generava un sovrano: nome e
  casata estratti da `data/rules/names.json`, titolo dedotto dal tipo di entità
  (`title_for`).
  - Ne uscivano re cittadini, capi di repubbliche inventati e signori di leghe e
    confederazioni che non hanno mai avuto un capo.
  - Firenze, per esempio, aveva un capo generato col titolo «capo della
    repubblica», non Cosimo de' Medici.
- Anche per i 112 governanti documentati la data di nascita era inventata:
  l'anno di inizio del regno meno un numero casuale (`birth_estimated`). L'età
  mostrata era quindi una stima.
- Errori puntuali nei dati:
  - Georgia: Alessandro I aveva il regno chiuso nel 1442, quindi al 1444 il
    gioco generava un re; il re corretto è Vakhtang IV.
  - K'iche': il «nome» del governante era il titolo della voce Wikipedia del
    regno.

## Fonti valutate

| Fonte | Licenza | Uso |
|---|---|---|
| Wikidata | CC0 per i dati strutturati (registro: `wikidata`) | **usata**: identità, nascita, morte, religione (P140), gruppo etnico (P172), cariche (P39), titoli (P97), capi di Stato (P35) |
| Wikipedia in inglese | CC BY-SA; citata solo come riferimento bibliografico, nessun testo copiato | voci delle persone citate in `rulers.json`, controllate con l'API (`citations.json`) |
| The Epoch Institute, *States Register* | CC BY 4.0 | valutata, non usata: contiene Stati, capitali e anni, nessun governante |
| WhoRuled | codice MIT; dati curati CC0, ma le righe importate da Wikipedia restano CC BY-SA; nessuna API | valutata, non usata: licenza mista per riga e nessun modo ripetibile di scaricare i dati |

## Come si ricostruisce

1. **Fonte d'autore**: `scripts/history/heads.js`.
   - Il Q-id Wikidata di ogni governante dei moduli regionali.
   - I governanti trovati per le entità che ne erano prive (58), ognuno
     cercato su Wikidata e controllato sulle date.
   - Le correzioni, ognuna con il motivo.
   - Per le entità senza un capo individuale, la voce `governance`:

     | Tipo | Significato |
     |---|---|
     | `collective` | consigli, assemblee, magistrature a rotazione (Lucca, Siena, San Marino, leghe, confederazioni) |
     | `vacant` | la carica esiste ed è vacante (Boemia in interregno, Kamakura kubō) |
     | `disputed` | pretendenti in lotta, nessun capo (Zeta, imamato zaydita, Aq Qoyunlu, Dukagjini) |
     | `unidentified` | il capo c'era, ma nessuna persona è identificata con fonti verificabili |
2. **Istantanea** (`node scripts/history/wikidata_rulers.js`): l'unico passo
   che usa la rete. Scrive `data/history/1444/wikidata.json` con:
   - la data dell'istantanea;
   - per ogni persona: revisione dell'elemento, etichette, dichiarazioni di
     nascita e morte (data, precisione, calendario, rango), religione, gruppo
     etnico, cariche e titoli con le date;
   - per ogni entità: la carica di capo di Stato e i capi.
3. **Confronto, offline** (`node scripts/history/run.js .`, modulo
   `wikidata_merge.js`):
   - **Date**: vale la dichiarazione di rango migliore, poi la più precisa
     (giorno, mese o anno; nulla di più vago). Le dichiarazioni discordanti sono
     elencate; se discordano le migliori, la data resta sconosciuta.
   - **Religione**: le dichiarazioni P140 in vigore il 1° gennaio 1444. Senza
     nessuna, la religione della carica ricoperta, e lo si dice.
   - **Cultura**: solo il gruppo etnico P172 non deprecato. Wikidata depreca
     quasi tutte queste dichiarazioni per le persone storiche, quindi la
     cultura è quasi sempre «non documentata». La cultura del territorio non è
     quella della persona e non viene usata.
   - **Associazione persona–entità**:

     | Stato | Significato |
     |---|---|
     | `confirmed` | una carica, un titolo o il P35 dell'entità, in vigore alla data |
     | `compatible` | date troppo imprecise |
     | `conflict` | contraddetta |
     | `not_in_wikidata` | nessuna dichiarazione lega la persona all'entità |
     | `no_item` | la persona non ha un elemento Wikidata |
   - Scrive `rulers.json` ed `entities.json` (campo `governance`), più il
     rapporto `data/history/1444/reports/rulers.md` e `rulers.json`.
4. **Fonti Wikipedia**: `scripts/check_history_sources.ps1` registra
   revisione e pagina di ogni voce citata.
5. **Validazione e campagna** (`aeternum_history validate|build --check`).
   - Controlla:
     - Q-id ben formati;
     - date e calendari validi;
     - nessun governante nato dopo il 1° gennaio 1444 o morto prima mentre regna;
     - non sia presenti insieme un governante e una voce `governance`.
   - Segnala i conflitti e le discordanze.
   - La campagna `world_1444` riceve:
     - nel `head`: `wikidata`, `short_name`, `full_name`, `birth`,
       `birth_calendar`, `death`, `religion` e `culture` con la loro fonte,
       `de_facto`, `association`;
     - senza un capo: `governance`.

Il gioco legge solo i file versionati e non usa mai la rete.

## Risultato al 1° gennaio 1444

Dal rapporto `data/history/1444/reports/rulers.md`.

| Misura | Numero |
|---|---|
| Entità politiche nello scenario | 300 |
| Con un governante storico identificato | 170 (56,7%; prima erano 112) |
| Associazione confermata da una dichiarazione Wikidata | 55 |
| In conflitto con Wikidata (Konrad von Erlichshausen: Wikidata gli dà il magistero 1450–1467 del nipote) | 1 |
| Persona su Wikidata ma senza una carica che la leghi all'entità | 112 |
| Persona senza elemento Wikidata (Abu al-Abbas Ahmad di Tlemcen, K'iq'ab) | 2 |
| Nascita documentata al giorno / solo all'anno o al mese | 62 / 66 |
| Religione documentata (di cui dalla carica) | 70 (2) |
| Cultura documentata | 1 |
| Governo collegiale / carica vacante / capo conteso / non identificato | 38 / 2 / 4 / 86 |
| Casi da rivedere a mano (conflitti, discordanze, bassa affidabilità, contese) | 38 |

Copertura e qualità:
- La copertura **non è del 100%**: 86 entità hanno un capo che le fonti
  consultate non permettono di identificare, soprattutto in Africa, nelle
  Americhe e nel Sud-Est asiatico, dove le cronologie sono tradizioni orali.
- **Nessuna voce è verificata da una persona**: tutte restano `draft`.

### Firenze e l'Italia

- **Firenze** resta una repubblica. La Signoria, presieduta dal gonfaloniere di
  giustizia, si rinnova ogni due mesi. Cosimo de' Medici (Q48544, nato il 27
  settembre 1389) ne è il capo di fatto dal 1434, senza una carica sovrana. Nel
  gioco ha il titolo «capo di fatto della Repubblica (nessuna carica sovrana)»
  e `de_facto: true`, non quello di re.
- **Lucca e Siena**: governi collegiali.
- **San Marino**: i due capitani reggenti, eletti ogni sei mesi.
- **Bologna**: Annibale I Bentivoglio, capo di fatto del comune sotto la
  sovranità papale.
- **Signorie e Stati principeschi**, ognuno con il suo signore:
  - Rimini: Sigismondo Malatesta;
  - Marca: Francesco Sforza;
  - Piombino: Paola Colonna;
  - Saluzzo: Ludovico I;
  - Trento: Alessandro di Masovia;
  - Monaco: Giovanni I Grimaldi.
- **Venezia e Genova**: i dogi Francesco Foscari e Raffaele Adorno.
- **Stato della Chiesa**: Eugenio IV.

## Nel gioco

- **Personaggi.** Il sovrano documentato (`sim::Character`) porta con sé
  `person` (Q-id), `short_name`, `full_name`, `birth_date` con il calendario,
  `religion` e `culture`.
  - Questi campi si mostrano e non entrano nella simulazione né nel checksum.
  - La simulazione usa un suo giorno di nascita: quello documentato quando il
    giorno è noto, altrimenti una stima dentro il mese o l'anno documentato,
    oppure quella di prima. Serve alle regole sulle età degli eredi generati e
    non viene mai mostrato.
- **Stati senza capo.** Uno Stato senza governante identificato ha una corte
  senza sovrano: nessuna successione e nessun erede inventato. La scheda dice
  che cosa lo governa.
- **Successori.** Un successore nato dalle regole del gioco è «generato dal
  gioco, non storico». Nella scheda dello scenario non resta nulla
  dell'identità del predecessore (`mirror_head`).
- **Età.** È calcolata sulla data della partita (`game::documented_age`):
  - si confronta anno, mese e giorno di nascita con la data di gioco;
  - deve uscire la stessa età per ogni giorno compatibile con la data
    documentata, altrimenti l'età è «non determinabile» (per esempio nascita
    nota solo all'anno) o «sconosciuta»;
  - mai «circa», mai un intervallo.
- **Calendario.** Le date prima del 1582 sono giuliane, come nelle fonti e
  nella data della campagna. Un giorno che Wikidata etichetta come gregoriano
  prima del 1582 può essere una data giuliana mal etichettata: valgono
  entrambe le letture e devono dare la stessa età.
- **Mappa.** Il nome breve del governante compare in un'etichetta propria sotto
  il nome dello Stato, solo quando il nome dello Stato è grande almeno 16 px.
  - Entra nel posizionamento delle etichette con priorità più bassa: dove non
    c'è spazio viene tolto, e il nome dello Stato resta.
  - Per un governo collegiale, vacante o conteso compare l'organo di governo;
    per un capo non identificato, nulla.
- **Tooltip.** Passando sopra il nome compaiono:
  - nome completo;
  - carica;
  - età;
  - religione;
  - cultura;
  - fonte (Wikidata Q-id) o «personaggio generato dal gioco».
- **Pannello.**
  - Nella Panoramica: nome, carica ed elenco di voci (età, religione, cultura,
    regno, casata, tratti, fonte).
  - L'erede, rientrato sotto un filetto.
  - Nessun riquadro riservato a un volto.
  - La scheda «Corte» riporta le stesse righe.
- **Salvataggi.** Formato 8, con l'identità del sovrano e dei personaggi. Un
  salvataggio di formato 7 perde il campo `portrait` e riprende l'identità
  dallo scenario per il sovrano che porta lo stesso nome.

## Ritratti: rimossi

Il sistema dei ritratti della fase precedente è stato tolto per intero:
- immagini storiche da Commons;
- ritratti dipinti dal codice;
- pipeline FLUX non eseguita;
- strumento `aeternum_portraits`, cartelle `assets/portraits`, `data/portraits`
  e `scripts/portraits`, regole `data/rules/portraits.json`.

Nessun modello di generazione di immagini resta tra le dipendenze. Il
prototipo Godot separato (`prototype/godot4-render`) conserva il suo segnaposto
di valutazione e non fa parte del gioco.

## Rifare tutto

```
node scripts/history/wikidata_rulers.js                              # rete: nuova istantanea Wikidata
node scripts/history/run.js .                                        # offline: dataset e rapporto
powershell -ExecutionPolicy Bypass -File scripts\check_history_sources.ps1
aeternum_history validate --root .
aeternum_history build --root .                                      # campagna world_1444
```

Test: `tests/test_rulers.cpp` e `tests/test_dynasty.cpp`. Controllano:
- età, date incomplete, calendario;
- tooltip e Stati senza capo;
- date del regno e della vita;
- salvataggio e migrazione;
- successione;
- nessun effetto dell'identità sulla simulazione;
- assenza di ritratti.

## Ancora da fare a mano

- Rivedere i 38 casi segnalati nel rapporto e approvare le voci (`review` con
  `github:` o `person:`).
- Cercare nelle fonti accademiche i capi delle 86 entità non identificate.
- Correggere su Wikidata il magistero di Konrad von Erlichshausen.
