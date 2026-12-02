# Fase 2.12.2 — regole di progettazione araldica

Valgono per ogni immagine nuova di stemmi, bandiere ed emblemi di AETERNUM e per i disegni del progetto
(`scripts/heraldry/design.js`).

## 1. Che cosa si può mostrare, in quest'ordine

1. **Documento d'epoca** (`design_type: historical`): la riproduzione di uno stemmario, di un sigillo, di un oggetto,
   con istituzione e diritti verificati. Si conserva com'è; si può solo ritagliare lungo il contorno, mai ridisegnare.
2. **Disegno moderno da fonti** (`historical_reconstruction`): un disegno, di Commons o del progetto, di armi che una
   fonte descrive. La composizione e gli smalti sono quelli della fonte; le scelte che la fonte lascia aperte sono
   scritte nel registro (`design_rationale`).
3. **Disegno originale** (`ai_original`): un emblema senza attestazione. Si fa solo se una tradizione araldica o
   emblematica esisteva davvero per quello Stato, e lo si dichiara come tale ovunque. Non è mai classe A né
   «ricostruzione documentata»: il controllo del registro lo rifiuta.
4. **Insegna provvisoria**: il colore della mappa in una cornice tratteggiata, disegnata dal gioco. Non è un asset e
   non entra nel registro. Si usa quando nessuna delle tre forme precedenti è possibile senza inventare.

Un'immagine più bella non sostituisce un'immagine meglio documentata.

## 2. Quando non si disegna un originale

Il brief chiede un emblema originale per le nazioni senza simbolo attendibile, «quando possibile». In questa fase non
ne è stato fatto nessuno, per due ragioni.

- **Europa, 28 nazioni ancora senza simbolo**, di cui 8 rientrano nel punto seguente: i regni indigeni delle Canarie
  (Gran Canaria, Tenerife) e le formazioni della steppa e del Caucaso (Grande Orda, Nogai, Circassi, Shamkhalato,
  Vjatka), più la Gazaria, colonia genovese di cui non è documentata un'insegna propria fra le fonti esaminate. Per le altre, nel 1444 l'araldica era in uso. Se le armi di uno Stato non sono
  documentate, uno scudo inventato sarebbe preso per le sue armi: sembrerebbe storia e non lo sarebbe. Rientrano qui:
  - Stati senza un'arma comune: la Confederazione elvetica, le signorie gaeliche, l'Unione di Kalmar;
  - Stati con armi note ma troppo complesse per un disegno fedele del progetto in questa fase: Norvegia, Slesia,
    Austria Interna, Provenza, Angiò, Nevers;
  - Stati per cui manca una fonte leggibile: Friburgo, Gattilusi, Zeta.

  Per questi il lavoro giusto è cercare una fonte o affidare il disegno a una persona.
- **Africa, Asia, Americhe e Oceania: 133 nazioni**, più le 8 dette sopra. Molte di queste culture politiche non usavano
  scudi araldici. Applicare uno scudo europeo, o scegliere un animale o un motivo «tipico» della regione, sarebbe proprio
  lo stereotipo che il brief vieta. Dove un emblema è documentato (mon, tamga, glifi, sigilli) è già nel registro, con
  la sua fonte.

Se una persona decide di volere comunque emblemi originali, devono partire da una scheda con:
- contesto storico e dinastia;
- simboli e colori documentati;
- motivo di ogni figura;
- elementi da evitare;
- forma dell'emblema adatta alla tradizione: scudo, rotella, vessillo, sigillo, tamga.

Il registro li accetta già come `ai_original`, con `generation_tool`, `generation_model`, `generation_prompt`,
`design_rationale` e `license_status`.

## 3. Grammatica comune dei disegni del progetto

| Elemento | Regola |
|---|---|
| Forma | scudo sannitico antico (*heater*), 6:7, per l'araldica europea. Per altre tradizioni la forma propria: rotella, drappo, sigillo |
| Smalti | oro (212,169,58), argento (242,238,228), rosso (178,39,45), azzurro (43,90,158), nero (38,35,31), verde (61,122,58), porpora (110,61,116) solo se documentata. Misurati, non saturi |
| Contrasto | metallo su colore e colore su metallo, salvo eccezioni documentate |
| Contorno | scuro (42,36,29), 5 px su 240: lo scudo resta leggibile su fondo chiaro e scuro |
| Figure | solo quelle della blasonatura; contorni puliti, nessun dettaglio sotto i 3 px a 72×48 |
| Vietato | ombre, gradienti, luci, effetti 3D, testo, motti, corone moderne, ornamenti esterni non documentati, copie con i colori cambiati |
| Formato | la stessa geometria scrive l'SVG (sorgente) e il PNG (texture del gioco), 240×280 con trasparenza fuori dallo scudo |

I disegni di Commons hanno stili diversi: piatti, con gradiente («Blason …»), con contorno sottile o spesso. Non sono
stati ridisegnati per uniformarli, perché ridisegnare un documento o un disegno documentato per renderlo «più bello»
è escluso. L'uniformità nel gioco la danno le cornici e le piastrine comuni (§ 4).

## 4. Come il gioco mostra i simboli

- **Stemmi**: a filo nel loro riquadro, proporzioni intatte.
- **Bandiere**: cornice di 1 px.
- **Emblemi e sigilli**: piastrina chiara color pergamena (236,226,200). Spesso sono tratti neri su fondo trasparente
  (mon, tamga, impronte di sigillo) che sul fondo scuro sparivano.
- **Nessun simbolo**: insegna provvisoria.

Nessuna scritta permanente indica l'origine. La provenienza (documento d'epoca, disegno moderno, disegno del
progetto, originale) è nella scheda «Simbolo» del pannello (riga «Origine dell'immagine»), nel registro e nella galleria.

## 5. Motivi e duplicati

Ogni immagine ha la sua impronta SHA-256. Due nazioni condividono un'immagine solo con un motivo scritto:
- Austria e Austria Anteriore: domini della stessa casa;
- Bizantino e Morea: il despotato è un appannaggio dei Paleologi.

Il test `HeraldryReview.EverySymbolShownHasItsFileItsLicenceAndANameToCredit` rifiuta ogni altra coppia. I disegni del
progetto finora sono due e non condividono motivi: la partizione del Vallese e le tre torri di San Marino. Il registro
dei motivi è il registro stesso: `heraldry_audit.json` elenca per ogni nazione tipologia e figura.
