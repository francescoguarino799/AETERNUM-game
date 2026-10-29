# Politica interna

Ogni Stato è governato attraverso le istituzioni del suo regime, da persone con
un nome, una famiglia, una fazione e interessi propri. Il giocatore non comanda
tutto: governa con il sostegno delle élite e può perderlo.

| | |
|---|---|
| Codice | `src/sim/politics.hpp`, `src/sim/politics.cpp` |
| Algoritmi | `src/sim/electoral.cpp`, portati da ElectoralSim ([ELECTORALSIM_INTEGRATION.md](ELECTORALSIM_INTEGRATION.md)) |
| Regole | `data/rules/politics.json` |
| Nomi | `data/rules/political_names.json` |
| Interfaccia | scheda «Politica» del pannello nazionale (`src/game/politics_card.cpp`) |
| Test | `tests/test_politics.cpp` |

## Regimi e istituzioni

All'inizio il regime si assegna in quest'ordine: per sigla, poi per tipo di
entità e regione. Le eccezioni:
- in Africa, nelle Americhe e in Oceania regni e imperi diventano «regni di capi
  e lignaggi», salvo che la corte sia musulmana: allora sono sultanati;
- un regno o un impero musulmano è un sultanato.

| Regime | Istituzioni | Fazioni |
|---|---|---|
| Monarchia feudale | consiglio del sovrano (6 incarichi di nomina); assemblea dei ceti solo dove esisteva (Stati generali, Cortes, Parlamento d'Inghilterra, Sejm, Dieta d'Ungheria, Riksdag…), **convocata, non eletta** | partito di corte, alta nobiltà, clero, città e mercanti, capitani |
| Monarchia assoluta | consiglio di Stato | come sopra, con la corte più forte e la nobiltà addomesticata |
| Monarchia costituzionale | parlamento **eletto** ogni 7 anni (Sainte-Laguë), gabinetto della coalizione (ElectoralSim) | partito del re, proprietari terrieri, interessi commerciali, riformatori, Chiesa, ufficiali |
| Repubblica oligarchica (Venezia, Genova, Firenze, Lucca, Siena, Ragusa, Novgorod…) | consiglio maggiore ripartito tra le famiglie (D'Hondt); Signoria eletta dal consiglio, con il capo (doge, gonfaloniere, rettore, posadnik) e il suo mandato | tre consorterie familiari in concorrenza, arti, clero; il **popolo minuto escluso** dalle istituzioni |
| Stato ecclesiastico | capitolo (per lo Stato della Chiesa, il collegio dei cardinali); consiglio di governo | curia, nobiltà vassalla, città, capitani al soldo |
| Confederazione (Svizzera, Hansa, Tre Leghe, Livonia…) | dieta dei membri, maggioranza dei due terzi | membri cittadini, comunità rurali, signori, clero |
| Impero di principi e città (Sacro Romano Impero) | **collegio dei sette elettori, i cui seggi sono i sovrani reali** di Magonza, Colonia, Treviri, Palatinato, Sassonia, Brandeburgo e Boemia (vacante: interregno); dieta; consiglio aulico | partito imperiale, elettori, principi e prelati, città imperiali |
| Sultanato | divano (gran visir, visir, defterdar, qadi, comandante) | corte, comandanti, ulema, notabili, mercanti |
| Khanato delle steppe | kurultai, consiglio dei bey | lignaggio del khan, clan, guide religiose, mercanti |
| Impero burocratico (Ming, Joseon, Đại Việt) | Gran Segreteria e ministeri | letterati, eunuchi, militari, famiglia imperiale |
| Shogunato | bakufu (kanrei, samurai-dokoro, mandokoro, shugo) | casa dello shōgun, kanrei, shugo, templi e corte |
| Regno di capi e lignaggi | consiglio dei capi | lignaggio reale, capi e anziani, custodi dei riti, guerrieri, mercanti |
| Repubblica rivoluzionaria (solo dopo una rivoluzione) | assemblea eletta, consiglio esecutivo di coalizione | moderati, radicali, generali, fedeli al vecchio regime |

Nessun parlamento moderno è imposto al XV secolo:
- le elezioni esistono solo nei regimi che le prevedono;
- le correnti della monarchia costituzionale non sono partiti contemporanei;
- regimi e fazioni condividono gli algoritmi (seggi, coalizioni) senza perdere
  le loro differenze.

## Persone e famiglie

### Generazione

- **Famiglie per fazione.** Ogni fazione ha 1–4 famiglie del suo rango: nobile,
  patrizia, di servizio a corte, militare, tribale, borghese, di chierici.
- **Membri.** Ogni famiglia nasce con un capo e un figlio o un parente.
- **Ingresso nelle istituzioni.** Ogni seggio e ogni incarico va a una persona
  di una famiglia delle fazioni previste, scelta per abilità adatta
  all'incarico, prestigio e influenza della famiglia. Se mancano persone, nasce
  un nuovo membro della famiglia, non un segnaposto.
- **Determinismo.** Tutto viene dai flussi casuali della partita (seme, Stato,
  giorno): la stessa partita ha le stesse persone. Il caricamento non genera
  nessuno.

### Nomi

Vengono da `political_names.json`: 29 tradizioni, scelte per sigla (Venezia,
Firenze, Genova, Lombardia, Roma, Napoli…) o per cultura.

| Elemento | Regola |
|---|---|
| Nome e cognome o casata | distinti dal titolo. Lo schema varia: `{given} {surname}` in Toscana, `{surname} {given}` in Ungheria, Giappone e Cina, nome e patronimico e cognome in Russia («Ivan Fëdorovič Bobrov»), nome e titolo onorifico nel mondo ottomano, senza cognome ereditario («Ishak Paşa»), nome «ibn» padre e nisba nel mondo arabo |
| Titolo onorifico | segue l'incarico dove era così: il visir ottomano diventa «Paşa» |
| Unicità | il nome è unico tra i vivi dello Stato; altrimenti si distingue dal padre («…, figlio di Ali») |
| Rami | una famiglia la cui tradizione ha esaurito i cognomi prende «(ramo N)» |
| Tradizioni senza elenco proprio | nomi e casate di `data/rules/names.json` |

**Cognomi reali, persone inventate.** I cognomi sono quelli diffusi nella
regione: famiglie patrizie veneziane, casate fiorentine, lignaggi ottomani,
casate giapponesi.
- Le persone sono inventate e lo dicono sempre: «personaggio generato dalla
  politica: non storico» e «Personaggio inventato dal gioco, non storico».
- Nessun cognome di un sovrano documentato del 1444 è usato (Foscari, Medici,
  Colonna, Grimaldi, Paleologo…). Il generatore li scarta confrontandoli con i
  nomi dei governanti dello scenario.

### Personaggi

Ogni personaggio politico ha:
- l'identità (`sim::Character`): nome, nascita, famiglia, padre, tratti di
  carattere di `dynasty.json`;
- il profilo politico (`sim::PoliticalProfile`): fazione, seggio, ambizione,
  lealtà, amministrazione, diplomazia, arte militare, prestigio, interessi,
  carriera, esilio.

Come agiscono i tratti:
- **lealtà e ambizione**: un capo ambizioso e poco leale aumenta i rancori
  della sua fazione e ne indebolisce il sostegno;
- **opportunisti**: in una rivolta cambiano parte;
- **leali**: non vengono puniti.

### Famiglie

Le famiglie (`sim::PoliticalFamily`, legate a una `Dynasty`) hanno rango,
origine (una provincia), prestigio, ricchezza, influenza, lealtà al regime,
alleanze, rivalità e incarichi ricoperti.

Ogni anno:
- l'influenza cresce con gli incarichi e la ricchezza con il rango;
- nascono figli, fino a 4 membri vivi per famiglia;
- avvengono matrimoni e rivalità;
- una famiglia senza vivi si estingue;
- una fazione rimasta senza famiglie ne vede emergere di nuove.

Si mettono in moto solo le persone che hanno un ruolo politico: nessuna
genealogia di tutta la popolazione.

### Personaggi storici e inventati

- **Sovrani documentati.** Restano quelli del dataset ([../rulers.md](../rulers.md)):
  guidano il partito di corte o, nelle repubbliche, la prima consorteria
  («Parte di Cosimo de' Medici»).
- **Seggi occupati da sovrani reali.** Il doge di Venezia nella Signoria è
  Francesco Foscari; gli elettori dell'Impero sono i sovrani reali dei loro
  Stati.
- **Tutti gli altri** sono generati. Non hanno mai un elemento Wikidata né il
  segno di personaggio storico.

## Fazioni, maggioranze e governo

Ogni mese, per ogni Stato:

1. **Potere.** Quota dal peso del regime e dell'era, dall'influenza delle
   famiglie e dai seggi, con quoziente Hare: le quote sommano a 1000.
2. **Sostegno al governo.** Dipende dagli interessi della fazione confrontati
   con lo stato delle cose: imposte, accentramento, guerra o pace, tesoro,
   rappresentanza nelle istituzioni rispetto al suo potere, stabilità, riforme.
   Pesano anche la memoria di concessioni, promesse e repressioni, i rancori
   recenti e il carattere del sovrano e dei membri.
3. **Sostegno al regime.** Distinto dal sostegno al governo, dipende anche
   dalla legittimità del regime.
4. **Obiettivo** della fazione: mantenere il governo, cambiarlo, riformare il
   regime o rovesciarlo.
5. **Capacità di agire.** Organizzazione e mobilitazione crescono quando vuole
   un cambiamento; repressione e tempo le spengono.
6. **Esercito.** La fedeltà al regime è la media del sostegno al regime delle
   fazioni, pesata sul loro peso nell'esercito.
7. **Governo.** Nelle monarchie lo guidano il sovrano e il suo consiglio; la
   maggioranza è il potere delle fazioni che lo sostengono. Nei regimi di
   coalizione è la coalizione connessa più coesa che abbia la maggioranza dei
   seggi (ElectoralSim), con la sua tensione e la stabilità prevista; ogni mese
   può perdere il membro meno convinto.

Sono quattro grandezze sempre distinte: il potere politico, il consenso al
governo, la legittimità del regime e la capacità materiale di agire.

## Tre livelli di crisi

| Livello | Quando | Che cosa succede |
|---|---|---|
| 1. Perdita della maggioranza | meno del 50% del potere (o dei seggi della coalizione) sostiene il governo | riforme bloccate, gettito ridotto, stabilità in calo. Si negozia: concessioni, nomine, una nuova coalizione, elezioni se il regime le prevede. In una monarchia feudale è una crisi a corte, senza elezioni. **Nessuna rivolta automatica** |
| 2. Perdita del controllo | meno del 40% del potere sostiene il regime | complotti, colpi di Stato dei capitani se l'esercito non è fedele, rivolte di fazioni organizzate (organizzazione e mobilitazione oltre le soglie) |
| 3. Crisi rivoluzionaria | l'opposizione supera l'**80%** del potere **e** in maggioranza vuole riformare o rovesciare il regime **e** non è frammentata (ElectoralSim: esiste una coalizione connessa) **e** è organizzata e mobilitata | può diventare una rivoluzione di tutta l'opposizione contraria al regime |

L'80% da solo non basta. `analyse_opposition` distingue l'opposizione che:
- vuole solo un nuovo governo;
- vuole riformare il regime;
- vuole rovesciarlo;
- è divisa in gruppi incompatibili;
- domina ma non è capace di agire.

Il motivo è scritto nella scheda.

## Rivolte e rivoluzioni

- **Mezzi limitati.** Una rivolta ha solo i mezzi reali delle sue fazioni: le
  leve che le famiglie possono pagare e i soldati che la seguono (in base al
  peso nell'esercito e alla sua infedeltà). Il totale non supera una quota delle
  forze dello Stato più quelle leve. Sotto i 500 uomini è una «rivolta senza
  mezzi» e si spegne.
- **Effetti sull'esercito.** I soldati che passano ai ribelli, e ogni mese i
  disertori, lasciano davvero i reggimenti dello Stato.
- **Guerra civile.** Blocca il reclutamento e consuma il tesoro.
- **Esiti**, secondo il rapporto di forze e l'obiettivo:

  | Esito | Effetti |
  |---|---|
  | repressione | mobilitazione spenta, memoria della repressione |
  | guerra civile | prolungata, poi decisa |
  | compromesso costituzionale | il regime passa al suo `reform_to` |
  | cambio di governo | |
  | trasformazione delle istituzioni | |
  | deposizione del sovrano | il capo dei vincitori sale al trono come personaggio generato; il vecchio sovrano è deposto ed esiliato, non ucciso |
  | vittoria rivoluzionaria | il regime passa al suo `overthrow_to`; per esempio una monarchia feudale diventa repubblica oligarchica, una repubblica una signoria |
  | cambio di dinastia | dove il regime rovesciato tornerebbe uguale (sultanato, khanato, impero di funzionari, shogunato, regno di lignaggi): il capo dei vincitori prende il trono e le istituzioni restano |

  Una riforma che porterebbe allo stesso regime non è una riforma: l'esito è un
  cambio di governo.

- **Dopo un cambio di regime**, le istituzioni si ricostruiscono:
  - le famiglie restano e passano alle fazioni del loro rango;
  - le fazioni rimaste senza famiglie ne vedono emergere di nuove;
  - i seggi si riempiono di nuovo.
- **Sorti individuali**, secondo ruolo, condotta, lealtà e carattere:
  - i vincitori guadagnano prestigio;
  - gli opportunisti sconfitti cambiano parte;
  - i perdenti in vista (incarichi, capi di fazione) vengono esiliati o
    giustiziati, e la loro famiglia perde influenza e prestigio;
  - i leali e chi non aveva ruoli non pagano.
- **Raffreddamento.** Dopo una rivolta ne serve un'altra solo con condizioni
  nuove: 10 anni prima di una nuova crisi rivoluzionaria.

## Effetti sulle altre meccaniche

| Meccanica | Effetto |
|---|---|
| Tasse | il gettito di ogni provincia è moltiplicato per `tax_permille`: cresce con l'accentramento, cala con la crisi |
| Stabilità | ogni mese di crisi la riduce: −0,04, −0,12 o −0,25 punti al livello 1, 2 o 3 |
| Riforme | bloccate dalla crisi |
| Reclutamento | impossibile durante una guerra civile |
| Esercito | diserzioni durante una rivolta |
| Tesoro | consumato dalla guerra civile |
| Successione | colpi di Stato e deposizioni passano dalle corti (`docs/dynasties.md`) |
| Diplomazia | i vicini vedono più debole uno Stato in crisi: le sue forze contano il 15% in meno con una crisi di controllo, il 25% con una crisi rivoluzionaria, il 40% in guerra civile, perché i suoi eserciti sono divisi. Uno Stato con una crisi oltre il livello 1 non apre guerre (`ai.internal_politics` di `diplomacy.json`) |

**Dilemmi delle decisioni.** Le concessioni stabilizzano ma indeboliscono
l'accentramento, e quindi il gettito; la repressione spegne la mobilitazione ma
accresce il risentimento e abbassa la stabilità.

**Evoluzione.** Il peso delle fazioni cambia con le ere: Tardo Medioevo, età
delle riforme religiose (dal 1520), dell'assolutismo (dal 1648), dei Lumi (dal
1750). Una monarchia feudale stabile si accentra; dal 1550, oltre il 60% di
accentramento, diventa assoluta.

## Società

I gruppi sociali sono la parte «Società» del ciclo: economia e società, poi
gruppi di potere e famiglie, istituzioni e decisioni, conseguenze politiche, e
di nuovo trasformazione della società. I dati non hanno popolazione: le quote
dei gruppi si ricavano ogni anno da ciò che il gioco conosce (`society` in
`politics.json`).

| Gruppo | Che cosa lo fa crescere | Fazioni che ne traggono potere |
|---|---|---|
| Nobiltà e proprietari terrieri | campagne, guerre; l'accentramento lo frena | nobiltà, elettori |
| Mercanti | sviluppo delle coste, pace, province sviluppate, debito | mercanti, interessi commerciali, borghesi, consorterie |
| Artigiani e corporazioni | province sviluppate, capitale | arti, borghesi, riformatori, radicali |
| Clero | stabile | clero |
| Funzionari | ampiezza dello Stato, accentramento | corte, funzionari |
| Uomini d'arme | guerre, eserciti permanenti | militari |
| Comunità rurali | campagne, debito | comunità rurali, popolo |

Due indicatori fanno da sostituti di meccaniche che l'economia non ha ancora:
- **urbanizzazione**: le province sviluppate (sviluppo 7 o più, e la capitale),
  quindi gli investimenti del giocatore e dell'IA;
- **commercio**: lo sviluppo delle coste in pace.

Funzionamento:
- **Quote.** Ogni gruppo ha una quota della società in millesimi (sommano a
  1000) e si muove di un terzo della distanza ogni anno.
- **Potere delle fazioni.** Il potere di una fazione si moltiplica per il
  rapporto tra la quota attuale dei suoi gruppi e quella iniziale, tra 0,5 e 2.
  All'inizio della partita quindi non cambia nulla; poi i mercanti di uno Stato
  costiero in pace, o i militari di uno Stato sempre in guerra, pesano di più.
- **Interfaccia.** La scheda mostra per ogni gruppo la quota, se cresce o cala,
  e il fattore che pesa di più.

## Perché

Il sostegno di una fazione è una somma di cause con il loro peso:
- i suoi interessi (imposte, accentramento, guerra, commercio, incarichi…);
- se è al governo o esclusa;
- concessioni, promesse, repressioni e rancori recenti;
- il deficit;
- il carattere del sovrano;
- i membri ambiziosi e poco leali.

La stessa funzione serve alla simulazione e alla scheda (`support_reasons`):
la scheda dice perché le due fazioni più ostili si oppongono, con le tre cause
più pesanti.

## Memoria

Ogni anno i personaggi politici generati morti da più di 40 anni vengono
dimenticati (`prune_political_dead`):
- le loro famiglie, gli incarichi registrati e la storia restano;
- il legame dei figli con un padre dimenticato diventa 0;
- sovrani, eredi e personaggi delle corti non vengono mai dimenticati.

Così i salvataggi non crescono senza limite in una partita di quattro secoli.

## Decisioni del giocatore

Nella scheda «Politica» dello Stato giocato. Ogni decisione dice prima che cosa
costa e, se non è possibile, perché.

| Decisione | Effetto |
|---|---|
| Privilegi a una fazione | sostegno +15%, accentramento −5% |
| Un incarico a una fazione | un suo membro sostituisce, nel consiglio, chi vi è più rappresentato |
| Reprimere la fazione più mobilitata | solo con un esercito fedele; stabilità −0,5 |
| Accentrare il potere | non durante una crisi |
| Indire elezioni | solo nei regimi elettivi |
| Cercare una nuova coalizione | solo nei regimi di coalizione |

L'intelligenza artificiale degli altri Stati negozia le proprie crisi con le
stesse decisioni.

## Interfaccia

La scheda «Politica» del pannello contiene, in ordine:
- la persona o la famiglia selezionata;
- crisi e rischi: l'analisi dell'opposizione e il perché delle due fazioni più
  ostili;
- le decisioni, cioè le leve, con le loro conseguenze;
- il governo: guida, coalizione, maggioranza, coesione;
- la società;
- regime ed era, legittimità, accentramento, gettito, fedeltà dell'esercito, le
  istituzioni e come si scelgono;
- ogni istituzione: i consigli incarico per incarico, le grandi assemblee per
  fazione (seggi e primi membri, tutti i nomi passando sopra);
- le fazioni, con potere, sostegno in parole e numeri, obiettivo e interessi;
- le famiglie più influenti;
- gli avvenimenti recenti.

Interazione:
- passando su un nome compare un tooltip: età (detta generata), famiglia,
  tradizione, incarico, fazione, interessi, ambizione, lealtà, abilità,
  carriera, carattere, «non storico»;
- un clic seleziona la persona o la famiglia e ne mostra i dettagli in testa
  alla scheda: membri, incarichi, alleanze, rivalità.

Nessun ritratto né avatar: nomi e tipografia.

Il diario annuncia ovunque crisi rivoluzionarie, rivolte, colpi di Stato e
cambi di regime; le crisi di governo e la vita delle famiglie solo per lo Stato
giocato.

## Salvataggi

Il formato 9 salva:
- Stati: istituzioni, seggi, fazioni, governo, crisi, rivolta, storia, società, mesi di guerra;
- profili politici;
- famiglie.

Un salvataggio di formato 8 riceve le istituzioni costruite dalla sua campagna,
sempre nello stesso modo. Il checksum comprende la politica solo quando è
installata.

## Misure

Su questa macchina, dai test e da `aeternum_sim run` con il seme 1444, 20 anni
senza giocatore:
- **all'inizio**: 300 Stati, 7323 persone politiche; la costruzione richiede
  circa 0,8 s e 12 mesi di politica circa 1 s;
- **dopo 20 anni**: 13 331 persone e 3579 famiglie; 267 famiglie estinte e 41
  emerse;
- **crisi aperte**: 437 di governo, 1 di controllo, 1 rivoluzionaria;
- **sollevazioni**: 2, vinte, con 2 repubbliche diventate signorie;
- **costo**: la simulazione passa da 2,7 a 3,7 ms per giorno.

Su 100 anni e tre semi (`docs/reports/politics/studio-100-anni.md`):
- 1914–2128 crisi di governo, 11–21 di controllo, 0–2 rivoluzionarie;
- 12–17 sollevazioni e 4–7 cambi di regime;
- circa 3550 famiglie vive, come all'inizio;
- circa 20 400 persone registrate;
- un costo di 3,6–4,3 ms per giorno.

## Limiti

- La disgregazione territoriale non c'è: il gioco non ha nazioni ribelli che
  prendano province.
- Le monarchie elettive (Polonia, Ungheria, Boemia) sono feudali con un'assemblea
  dei ceti; l'elezione del re alla successione non è simulata.
- I gruppi sociali non hanno popolazione: le quote sono indicatori ricavati
  dall'economia, e commercio e urbanizzazione sono sostituti finché l'economia
  non li simula.
- La politica non è mai stata vista a schermo né giocata: è provata dai test e
  dagli studi automatici di 100 anni (`docs/reports/politics/`).
- I pesi, le posizioni e le soglie sono scelte di progetto, non misure storiche.
- I cognomi esauriti producono famiglie «(ramo N)» nelle tradizioni con pochi
  nomi.
