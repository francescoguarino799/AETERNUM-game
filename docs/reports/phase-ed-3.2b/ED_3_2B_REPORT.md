# ED-3.2B — Calibrazione dell'evoluzione indipendentista

Macrofase «Evoluzione dinamica del mondo e degli Stati». Fasi precedenti: ED-3.2 («Ribellioni, rivolte e guerre civili»)
ed ED-3.3 («Nascita e dissoluzione delle nazioni»), entrambe proposte come completate con riserve.

Esito proposto: **completata con riserve** (sezioni 17–18). In attesa della revisione del proprietario. ED-3.4 non è
iniziata.

Tutti i numeri di questo documento sono misurati con `tests/bench_rebellion_balance.cpp` (attivo solo con
`AETERNUM_ED32B_BENCH`), sugli stessi seed prima e dopo. I dati grezzi riassunti sono in
[ed32b_measurements.json](ed32b_measurements.json). «Prima» è il codice di ED-3.3 così come consegnato; «dopo» è il
codice calibrato. Le misure «prima» delle campagne con crisi sono state rifatte con la telemetria corretta (la prima
versione del banco contava come «organizzati» anche i movimenti finiti); i checksum delle due esecuzioni coincidono.

## 1. Diagnosi iniziale

Audit di ED-3.1 (politica), ED-3.2 (`data/rules/rebellion.json`, `src/sim/rebellion.cpp`) ed ED-3.3
(`src/sim/state_formation.cpp`), poi misura. Matrice diagnostica, campagne ordinarie, 10 seed × 50 anni = 500 anni-mondo,
scenario 1444, IA completa, nessun giocatore che agisce:

| Passaggio | Frequenza misurata (prima) | Condizione richiesta | Motivo del blocco |
|---|---|---|---|
| Provincia scontenta (≥ 330) | 67 795 province-mese | cause positive × fattore del regime | — |
| Provincia in opposizione (≥ 420) | 9 109 province-mese, tipo dominante: indipendenza 5 888, popolare 3 204 | `opposition_from` 420 | — |
| Nascita di un movimento | 138 (67 indipendentisti, 70 popolari, 1 politico) | ≥ 2 province connesse ≥ 420 dello stesso tipo | — |
| Movimento organizzato (organizzazione ≥ 300) | 8 (4 indipendentisti) | `movement_from` 300 | organizzazione massima < 300 in 62 movimenti indipendentisti su 66 |
| Insurrezione | 0 | organizzazione ≥ 600 **e** sostegno ≥ 500 per 3 mesi | sostegno massimo 400–499 in 60 movimenti indipendentisti su 66 |
| Guerra civile | 0 | insurrezione | — |
| Intervento dell'IA su un movimento indipendentista | 0 | organizzazione ≥ 400 | il movimento non ci arriva |
| Autonomia | 0 | IA (organizzazione ≥ 400, sostegno ≥ 600) o compromesso | — |
| Dichiarazione / nuovo Stato | 0 / 0 | regione autonoma da 24 mesi, malcontento ≥ 300 | nessuna regione |
| Scioglimento | 56 indipendentisti, 66 popolari, **senza alcun intervento** | sostegno < 300 per 6 mesi o province calmate | — |

L'unica fonte dei movimenti indipendentisti nelle campagne ordinarie è la causa `ceded` (250 punti, provincia ceduta per
trattato). Da sola porta il malcontento appena sopra 420. L'organizzazione cresce di (sostegno − 420)/4 al mese e perde
20 per ogni provincia con un esercito dello Stato: le province dei movimenti avevano un esercito nel 41 % dei mesi
attivi. Il movimento resta intorno a 100 di organizzazione e si spegne dopo 41 mesi in media.

Con le guerre d'indipendenza forzate (7 varianti × 3 seed × 20 anni) e le crisi forzate (9 varianti × 3 seed × 30 anni)
sono emersi **difetti strutturali**, non di bilanciamento:

1. **L'autonomia cancellava l'indipendentismo.** Dopo un'autonomia (dell'IA o di un compromesso) le province si calmano
   sotto `leave_below`, escono dal movimento, l'elenco si svuota e il movimento si scioglie. La regione autonoma di
   ED-3.3 dipende dalle province del movimento, quindi spariva anch'essa: `autonomous_region_end` falso in **21 guerre su
   21**.
2. **I ribelli vincenti accettavano un compromesso.** `negotiate` era accettato quando i ribelli erano forti (rapporto ≥
   500): un movimento a un passo dalla vittoria si accontentava dell'autonomia.
3. **Guerre civili eterne.** 7 guerre su 21 erano ancora aperte dopo 20 anni. Esempio misurato: l'unico esercito della
   Castiglia resta 20 anni nella guerra contro Granada, i ribelli baschi (670 uomini) non attaccano, le forze sono troppo
   squilibrate per lo «stallo» (rapporto 600–1600) e l'IA non tratta mai.
4. **La vittoria confrontava le forze totali**, ovunque si trovassero, comprese quelle impegnate all'estero.
5. **`weak_months` contava anche durante la guerra.** Dopo un compromesso, un movimento con 121 mesi «deboli» accumulati
   in armi si scioglieva il mese seguente.
6. **Nessuna riattivazione.** Una regione autonoma non poteva tornare a un movimento: un nuovo scontento faceva nascere
   un movimento diverso, senza la sua identità, origine e data di autonomia.
7. **Cause di scioglimento indistinguibili.** Un unico testo («il malcontento si è spento») per due cause diverse.

## 2. Catena causale delle indipendenze

```
cause misurate (ceded, crisi dello Stato) ─► malcontento della provincia ─► opposizione (≥ 420, ≥ 2 province)
   ─► movimento (organizzazione ≥ 300) ─► insurrezione (organizzazione ≥ 600, sostegno ≥ 500, 3 mesi)
   ─► guerra civile ─┬─ vittoria militare dei ribelli ─► fondazione (ED-3.3) o «vittoria senza fondazione»
                     ├─ vittoria del governo
                     ├─ stallo (anche «congelata», ED-3.2B) ─► trattativa
                     │      ├─ regione già autonoma ─► accordo d'indipendenza ─► fondazione (ED-3.2B)
                     │      └─ altrimenti ─► compromesso: autonomia (rafforzata)
                     └─ IA: autonomia a un movimento non armato
autonomia ─► regione autonoma (sopravvive al movimento, ED-3.2B) ─► consolidamento (anni, malcontento smorzato)
   ─► nuove tensioni ─┬─ dichiarazione (24 mesi di autonomia, malcontento ≥ 300, ≥ 2 province; ED-3.3)
                      └─ riattivazione dello stesso movimento (ED-3.2B) ─► di nuovo insurrezione o trattativa
```

Nessun passaggio ha un timer che forza la secessione: ogni freccia ha una condizione verificabile sullo stato del
mondo.

## 3. Parametri precedenti

| Parametro (`data/rules/rebellion.json` o codice) | Valore precedente |
|---|---|
| `outcomes.stalemate_months` / `stalemate_low` / `stalemate_high` | 6 / 600 / 1600 (unica via per lo stallo) |
| forze dello Stato nella guerra civile (`state_men`) | tutti gli uomini dello Stato, ovunque |
| accettazione di `negotiate` | rapporto ≥ 500 o stallo o organizzazione < 400 |
| IA: trattare in armi | stallo, o rapporto ≥ 800 dopo 3 mesi di guerra |
| esito di un compromesso indipendentista | sempre autonomia |
| province che lasciano un movimento | tutte quelle sotto `leave_below` 280 |
| `weak_months` | contato in ogni stadio |
| testo di scioglimento | uno solo |
| tipo di una provincia autonoma | il tipo dominante delle sue cause |

## 4. Parametri modificati

| Modifica | Prima | Dopo |
|---|---|---|
| M1 `outcomes.stalemate_long_months` (nuovo) | assente | 24: una guerra senza battaglie né province prese da 24 mesi è uno stallo, qualunque siano le forze |
| M2 forze dello Stato (`home_men`) per vittoria, quota da guerra civile, stallo, trattativa, IA | tutti gli uomini | uomini sulle province proprie dello Stato |
| M3 accettazione di `negotiate` | come sopra | come sopra, ma **mai** se i ribelli hanno avuto la forza di vincere nell'ultimo mese (`strong_months > 0`) |
| M4 esito della trattativa con una regione già autonoma | autonomia | accordo d'indipendenza: `end_conflict("rebels")`, quindi fondazione secondo ED-3.3 |
| M5 IA: trattare in armi | stallo o rapporto ≥ 800 | nessuna offerta a ribelli vincenti; per una regione già autonoma rapporto ≥ 1000 (o stallo) |
| M6 territorio della regione | le province autonome escono dal movimento quando si calmano | restano al movimento indipendentista anche calme; il movimento sciolto conserva il territorio |
| M7 riattivazione (nuovo evento `movement_reactivated`) | assente | una regione autonoma con ≥ 2 province connesse ≥ 420 riattiva lo stesso movimento |
| M8 tipo di una provincia autonoma | tipo dominante | indipendenza, se ha almeno una causa indipendentista (le istituzioni della regione raccolgono lo scontento) |
| M9 `weak_months` | ogni stadio | solo per un movimento non armato |
| M10 testo di scioglimento | «sciolto: il malcontento si è spento» | lo stesso quando le province si sono calmate; «sciolto: sostegno troppo debole per N mesi» quando il sostegno è restato sotto soglia |

Nessun valore economico, militare globale o dato storico del 1444 è stato toccato. Nessun nuovo campo nel salvataggio:
il formato resta 30.

## 5. Motivazione di ogni modifica

- **M1.** Diagnosi 3: con forze molto squilibrate ma lontane non c'era alcuna uscita. Ventiquattro mesi (4 volte lo
  stallo ordinario) sono abbastanza da non toccare le guerre combattute. Effetto misurato: guerre aperte dopo 20 anni da
  7/21 a 0/21; nelle crisi «ceded» da 2 a 0. Effetto collaterale: uno Stato forte ma distratto da una guerra esterna
  arriva più spesso a un compromesso (autonomia) invece che a una vittoria.
- **M2.** Diagnosi 4 e richiesta del brief di distinguere le forze. Si contano gli eserciti che stanno sul territorio
  dello Stato in quel mese: un esercito all'estero conta di nuovo appena rientra, quindi non è una penalità per chi è in
  guerra. La scheda «Rivolte» mostra entrambi i numeri. Effetto collaterale: uno Stato con tutti gli eserciti oltre
  confine può perdere una guerra civile in 3 mesi.
- **M3.** Diagnosi 2. Un movimento che ha le forze per vincere non tratta.
- **M4, M5.** Ciclo progressivo richiesto dal brief: a una regione che ha già l'autonomia e riprende le armi non resta
  nulla da concedere se non l'indipendenza. L'IA lo offre solo quando non può fare di meglio (stallo o ribelli forti
  almeno quanto lo Stato in casa). Test B5 e B6.
- **M6.** Diagnosi 1, il difetto principale. L'autonomia deve consolidare, non cancellare. Effetto misurato: regione
  presente a fine guerra da 0/21 a 20/21; mesi-regione nelle crisi «ceded» da 74 a 1 553.
- **M7, M8.** Diagnosi 6. La riattivazione mantiene identità, origine, obiettivi, data di autonomia. M8 serve perché nelle
  province autonome la causa territoriale è smorzata del 70 % e una crisi dello Stato vi farebbe nascere solo movimenti
  popolari. Effetto misurato: **0 riattivazioni** nelle campagne (sezione 17).
- **M9.** Diagnosi 5. Effetto: dopo un compromesso il movimento sopravvive almeno 6 mesi e si scioglie solo se resta
  debole senza armi.
- **M10.** Telemetria richiesta dal brief: ogni scioglimento ha una causa leggibile.

Modifiche **valutate e scartate**, per mancanza di una motivazione nei dati:

- abbassare le soglie di insurrezione o organizzazione per le campagne ordinarie (forzerebbe il risultato);
- fare di `local_power` una causa indipendentista (è un potere feudale sotto il sovrano);
- attivare la causa `culture` (lo scenario non ha la cultura delle province: 0 su 2 934).

## 6. Comportamento dell'IA prima e dopo

Azioni dell'IA misurate (contatori `ai_diagnostics`):

| | Crisi prima | Crisi dopo | Guerre prima | Guerre dopo |
|---|---|---|---|---|
| autonomia | 6 | 6 | 0 | 0 |
| trattativa | 14 | 21 | 13 | 21 |
| concessione | 24 | 24 | 10 | 6 |
| arresto | 17 | 18 | 0 | 0 |
| repressione | 1 | 1 | 1 | 0 |
| reclutamento | 3 | 12 | 75 | 50 |

Prima l'IA trattava con ribelli vincenti, che accettavano un'autonomia. Ora non fa offerte che verrebbero rifiutate. Una
guerra congelata porta comunque alla trattativa. Con una regione già autonoma la trattativa significa indipendenza, e
l'IA la apre solo in stallo o in inferiorità. Le concessioni di autonomia ai movimenti disarmati sono invariate (6):
restano condizionate a organizzazione ≥ 400 e sostegno ≥ 600.

## 7. Risultati delle campagne ordinarie

10 seed (1444–1453) × 50 anni, IA completa:

| | Prima | Dopo |
|---|---|---|
| movimenti nati | 138 (67 indip., 70 pop., 1 pol.) | 138 (identico) |
| organizzati | 8 (4 indip.) | 8 |
| insurrezioni / guerre civili | 0 / 0 | 0 / 0 |
| autonomie / riattivazioni | 0 / 0 | 0 / 0 |
| dichiarazioni / nuovi Stati | 0 / 0 | 0 / 0 |
| Stati dissolti | 0 | 0 |
| invarianti violati | 0 | 0 |
| scioglimenti indipendentisti per causa | 56 «malcontento spento» | 32 «malcontento spento», 24 «sostegno troppo debole» |

Le simulazioni sono identiche prima e dopo, perché nessun movimento arriva alle armi e le regole cambiate non entrano in
gioco. L'unica differenza è il testo che ora distingue le due cause di scioglimento.

**Il mondo del 1444 è stabile per costruzione, non per un difetto:** l'unica causa indipendentista disponibile è la
cessione per trattato, che da sola non arma un movimento, e lo scenario non ha cultura né religione per provincia.

## 8. Risultati delle campagne con crisi

9 varianti × 3 seed (1444–1446) × 30 anni = 810 anni-mondo. Le condizioni sono tenute su Castiglia, Inghilterra,
Ungheria e Boemia per i primi 5 anni, poi lasciate libere, e sono applicate in memoria: nessun file di scenario è
modificato. Varianti: stabilità −3, legittimità 15 %, crisi politica 3, imposte alte, successione contestata
(`assess_contest`), guerra esterna (`declare_war_on`), più crisi insieme, 4 province cedute per trattato a ciascuno + crisi
di stabilità, regioni autonome iniziali + crisi.

| Totale crisi | Prima | Dopo |
|---|---|---|
| movimenti nati (indip.) | 410 (159) | 407 (155) |
| organizzati (indip.) | 64 (20) | 66 (22) |
| insurrezioni (indip.) | 23 (3) | 26 (4) |
| guerre civili (indip.) | 21 (2) | 23 (2) |
| guerre finite / aperte a fine corsa | 15 / 3 | 17 / 0 |
| vittorie del governo / dei ribelli / compromessi | 1 / 6 / 14 | 2 / 5 / 21 |
| autonomie concesse dall'IA | 6 | 6 |
| mesi-regione autonoma | 2 707 | 4 469 |
| riattivazioni | — | 0 |
| nuovi Stati | 3 (tutti nella variante con autonomie forzate) | 4 (3 + 1 nella variante «ceded») |
| Stati dissolti / fondazioni fallite / invarianti violati | 0 / 0 / 0 | 0 / 0 / 0 |

Il nuovo Stato della variante «ceded» (seed 1446) percorre l'intera catena senza interventi dopo l'avvio:
- province polacche cedute all'Ungheria;
- crisi di stabilità;
- movimento indipendentista;
- autonomia concessa dall'IA;
- il movimento si scioglie e la regione sopravvive;
- dichiarazione: «Repubblica di Pol Greater Poland».

Dichiarazioni bloccate (mesi-regione, dopo): «sostegno insufficiente: le province autonome sono soddisfatte» 3 402,
«province autonome insufficienti» 668, «autonomia troppo recente» 399. L'autonomia consolida davvero, come richiesto
(«può durare decenni»).

## 9. Risultati delle guerre d'indipendenza

Un movimento indipendentista della Castiglia in guerra civile, 3 seed × 20 anni per variante:

| Variante | Prima | Dopo |
|---|---|---|
| Stato «superiore» (la Castiglia con il suo esercito, impegnato a Granada) | 1 compromesso, 2 aperte dopo 20 anni; regione 0/3 | 3 compromessi dopo stallo congelato (25 mesi); regione 3/3 |
| Stato superiore in casa (variante nuova, esercito libero ≈ 4× i ribelli) | — | 2 vittorie del governo (85 e 92 mesi), 1 compromesso (161 mesi) |
| Stato equivalente | 3 compromessi (76–135 mesi); regione 0/3 | 3 compromessi (29–74 mesi); regione 3/3 |
| Stato debole (eserciti eliminati, poi ricostruiti) | 3 compromessi a 4 mesi; regione 0/3 | 3 compromessi a 4 mesi; regione 3/3 |
| Stato in guerra esterna (Portogallo) | 1 vittoria del governo, 1 compromesso, 1 aperta; regione 0/3 | 1 vittoria del governo, 2 compromessi; regione 2/3 |
| Ribelli con la capitale | la capitale è ripresa subito; 1 compromesso, 2 aperte; regione 0/3 | ripresa subito; 3 compromessi a 26 mesi; regione 3/3 |
| Sostegno territoriale forte (6 province, 850) | 3 compromessi a 7 mesi; regione 0/3 | 3 compromessi a 7 mesi; regione 3/3 |
| Sostegno limitato (2 province, 450) | 1 compromesso, 2 aperte | 3 compromessi a 25 mesi; regione 3/3 |

Esiti osservati: vittoria del governo, compromesso con autonomia rafforzata, stallo congelato con conseguenze. Nei test
deterministici (B5, S03) sono verificati anche l'accordo d'indipendenza e la vittoria militare con fondazione.

**Nessuna vittoria militare dei ribelli** nelle 24 guerre simulate: lo Stato ricostruisce i suoi eserciti prima che i
ribelli tengano per 3 mesi il doppio delle sue forze in casa. Lo Stato debole tratta al quarto mese, i ribelli non sono
abbastanza forti per rifiutare e ottengono l'autonomia. È coerente con le regole, ma rende la vittoria militare rara
(sezione 18).

## 10. Numero di nuove nazioni

- **Ordinarie:** 0 → 0 in 500 anni-mondo.
- **Crisi:** 3 → 4 in 810 anni-mondo. Le 3 già presenti prima vengono dalle regioni autonome create dal banco; quella
  nuova da una crisi territoriale avviata con una cessione per trattato.
- **Guerre:** 0 → 0 in 20 anni per variante. L'esito è un'autonomia che resta come regione e può arrivare a una
  dichiarazione solo quando torna il malcontento.
- **Fondazioni fallite:** 0 prima e dopo.

## 11. Numero di Stati dissolti

0 prima e dopo in tutte le campagne. La dissoluzione resta rara: richiede la perdita di tutte le province (ED-3.3) e in
nessuna campagna uno Stato è stato smembrato dalle sue rivolte. Il codice di ED-3.3 sulla dissoluzione non è cambiato.

## 12. Durata dei movimenti

| Durata media dei movimenti indipendentisti finiti | Prima | Dopo |
|---|---|---|
| ordinarie | 41,4 mesi (58 movimenti) | 41,4 mesi (58 movimenti) |
| crisi «ceded» | 31,8 mesi | 48,1 mesi |
| crisi «legittimità» | 45,0 mesi | 30,2 mesi |
| guerre (tutte le varianti) | 25–57 mesi | 26–68 mesi |

Le cifre per variante sono in `ed32b_measurements.json` (campo `dur`).

## 13. Durata delle guerre

Guerre civili d'indipendenza delle varianti di guerra, dall'inizio alla fine:

- **Prima:** 14 finite in 74 mesi in media, 7 ancora aperte dopo 240 mesi.
- **Dopo:** 21 su 21 finite, in 33 mesi in media. Vanno da 4 mesi (Stato debole) a 188 mesi (Stato in guerra esterna con
  combattimenti veri). Con lo Stato superiore in casa la media è 112 mesi.

Nelle crisi, la durata media delle guerre civili finite passa da 7,4 a 14,8 mesi («legittimità») e da 4,8 a 11,2 mesi
(«più crisi»): la trattativa non arriva più quando i ribelli stanno vincendo.

## 14. Esiti dei compromessi

Prima, ogni compromesso indipendentista si chiudeva con lo scioglimento del movimento entro 1–14 mesi e con la
scomparsa della regione (0/21).

Dopo, un compromesso:
- dà l'autonomia;
- lascia il movimento come opposizione in tregua;
- se il sostegno resta sotto 300 per 6 mesi, lo scioglie ma conserva il territorio come regione (20/21 nelle guerre).

Da lì:
- la regione può dichiararsi indipendente secondo le regole di ED-3.3;
- oppure il movimento può essere riattivato;
- se riprende le armi, la trattativa successiva è un accordo d'indipendenza.

Nelle campagne misurate non è avvenuta nessuna riattivazione: le province autonome restano sotto 420 di malcontento
(sezione 17).

## 15. Risultati CI e Release

In sequenza, mai in parallelo.

- **CI** (`build/ci`): 1589 test.
  - 1584 passati, 4 saltati (banchi ED-3.2, ED-3.3, ED-3.2B e il test GRIB senza file).
  - 1 fallito: `Merchants.Performance`, un test di tempo. È stato eseguito mentre 9 processi del banco occupavano la CPU
    (1094 ms con, 566 ms senza). Ripetuto da solo: passato.
- **Release** (`build/release`): 1585 passati, 0 falliti. Comprende `Merchants.Performance` a macchina libera.

Test nuovi in `tests/test_state_formation.cpp`, suite `RebellionCalibration`:

| Test | Verifica |
|---|---|
| B1 | le forze della guerra civile sono quelle in casa |
| B2_B3 | la regione autonoma conserva il territorio dopo lo scioglimento; il malcontento la riattiva con lo stesso id e un evento `movement_reactivated` |
| B4 | i ribelli vincenti rifiutano la trattativa |
| B5 | una regione autonoma in armi tratta e fonda il suo Stato |
| B6 | senza autonomia precedente la trattativa resta un'autonomia e la regione esiste |

Tutti i test di ED-3.1, ED-3.2 ed ED-3.3 passano.

## 16. Benchmark

Stesso processo, due corse consecutive; conta la seconda, perché la prima simulazione di un processo è più veloce. Sono
compresi i campionamenti mensili del banco.

| ms per anno simulato (seed 1444, 10 anni) | Prima | Dopo |
|---|---|---|
| ordinaria, corsa A / B | 2 787 / 2 755 | 2 656 / 2 770 |
| crisi «legittimità» (guerre civili), corsa A / B | 2 818 / 2 795 | 2 653 / 2 749 |

Banco ED-3.2 (`RebellionBench`, stress, ms per mese):

| Passaggio | Prima | Dopo |
|---|---|---|
| malcontento | 4,35 | 4,17 |
| movimenti | 3,57 | 2,61 |
| IA | 0,39 | 0,37 |
| ordini degli eserciti | 1,61 | 1,56 |
| tre mesi interi | 534,6 | 527,9 |

Nessun peggioramento oltre il rumore. La telemetria non costa nulla a runtime: vive nel banco e legge eventi e contatori
già registrati. Fondazioni e dissoluzioni non sono cambiate: per i loro costi valgono i numeri di ED-3.3 (fondazione
40 ms in media, 63 ms al massimo; dissoluzione 45 ms).

Determinismo: le 10 campagne ordinarie e le 27 crisi, eseguite due volte in processi diversi, danno gli stessi
checksum. Nessuna sorgente casuale esterna è stata aggiunta.

## 17. Problemi aperti

1. **Nelle campagne ordinarie non nasce nessuno Stato.** La causa è di bilanciamento e di dati, non strutturale: l'unica
   causa indipendentista disponibile è la cessione per trattato, che non arma un movimento. Non è stata forzata.
   Servirebbero cause territoriali nuove misurate dalla simulazione, ad esempio una cultura per provincia, oggi assente
   nello scenario.
2. **Riattivazione mai osservata in campagna.** La regola funziona (test B2_B3), ma in 1 310 anni-mondo nessuna regione
   autonoma è tornata sopra 420 di malcontento. L'autonomia smorza del 70 % le cause locali e la crisi dello Stato da sola
   raramente basta. È coerente con «l'autonomia può durare decenni»; non è stato verificato che accada.
3. **Vittoria militare dei ribelli mai osservata** nelle 24 guerre simulate. Lo Stato ricostruisce gli eserciti prima
   delle soglie di vittoria (`win_men_ratio` 2000 per 3 mesi). L'esito militare ribelle è verificato solo nei test
   deterministici.
4. **Accordo d'indipendenza mai osservato in campagna.** Richiede una regione già autonoma che riprenda le armi, e quindi
   una riattivazione (punto 2). È verificato solo dal test B5.
5. **La trattativa precoce con uno Stato debole** (quarto mese) produce sempre un'autonomia. È coerente, ma rende raro
   l'esito militare.
6. **L'IA militare dello Stato** non richiama gli eserciti da una guerra esterna per una guerra civile. M1 limita la
   durata delle guerre congelate, ma la causa resta nell'IA militare, fuori dal perimetro di questa calibrazione.
7. **Variante «superiore»:** la Castiglia del 1444 ha un solo esercito, impegnato a Granada. Per uno Stato davvero
   superiore in casa è stata aggiunta la variante `superior_at_home`, che non ha una misura «prima».

## 18. Rischi di bilanciamento

- **M2:** uno Stato con tutti gli eserciti oltre confine può perdere una guerra civile in 3 mesi se i ribelli hanno
  truppe. Non è emerso nelle campagne, perché le insurrezioni restano rare.
- **M1:** le guerre congelate finiscono più spesso in autonomia, quindi gli Stati forti ma distratti concedono di più.
- **M8:** in una regione autonoma ogni crisi alimenta il movimento autonomista e non un movimento popolare. Le regioni
  autonome possono quindi diventare il luogo dove le crisi dello Stato diventano secessione. È voluto, ma da osservare
  nelle partite lunghe.
- **M4:** la sequenza autonomia → nuova rivolta → stallo porta a un nuovo Stato senza vittoria militare. È la via
  «negoziata» richiesta dal brief; se le riattivazioni diventassero frequenti, aumenterebbe le frammentazioni.
- Le misure valgono per lo scenario 1444 e per gli Stati scelti dal banco (Castiglia, Inghilterra, Ungheria, Boemia).
  Altri Stati, con altri regimi ed eserciti, possono comportarsi diversamente.

## 19. Compatibilità con ED-3.1, ED-3.2 ed ED-3.3

- **Nessun sistema riscritto né parallelo.** Le modifiche sono in `src/sim/rebellion.cpp`:
  - `home_men`;
  - accettazione e IA della trattativa;
  - accordo d'indipendenza tramite `end_conflict` di ED-3.2, che chiama `found_from_movement` di ED-3.3;
  - territorio della regione;
  - riattivazione;
  - `weak_months`;
  - testi di scioglimento.
  Più un parametro in `data/rules/rebellion.json` e due righe della scheda «Rivolte».
- `src/sim/state_formation.cpp` non è cambiato: la regione autonoma, la dichiarazione e la fondazione transazionale
  sono quelle di ED-3.3.
- **Salvataggi:** nessun campo nuovo, formato 30 invariato. Un salvataggio di ED-3.3 si carica e prosegue con le regole
  nuove.
- I tre messaggi esistenti di ED-3.2 restano. Il testo «sciolto: il malcontento si è spento» resta per le province
  calmate.
- Tutti i test di ED-3.1, ED-3.2 ed ED-3.3 passano in CI e in Release.

Verifica a schermo: non eseguita. Le modifiche all'interfaccia si limitano a due righe di testo nella scheda «Rivolte».
Nessuna partita è stata giocata.
