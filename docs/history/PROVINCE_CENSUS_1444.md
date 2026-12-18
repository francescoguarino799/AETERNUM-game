# Censimento delle province senza proprietario (1444)

Fase 5.2, 16 dicembre 2026. Questo documento contiene il metodo, la copertura e i risultati del censimento. Le categorie e le regole sono in [PROVINCE_CLASSIFICATION_RULES.md](PROVINCE_CLASSIFICATION_RULES.md); il formato dei dati è in [HISTORICAL_PROVENANCE_SCHEMA.md](HISTORICAL_PROVENANCE_SCHEMA.md) §8.

**In sintesi.** Tutte le 1.217 province che lo scenario 1444 lascia senza proprietario hanno un record. Nessun record è approvato. 1.176 sono classificate come abitate senza un'organizzazione politica identificata (F), sulla base di un'unica fonte enciclopedica per regola. 5 sono disabitate con una fonte che lo afferma (G). 36 restano non documentate (H). Le categorie A–E, che descrivono organizzazioni politiche, non sono ancora usate: nessuna affermazione rivista sostiene un'organizzazione a scala di provincia. Avere una riga nell'inventario **non** significa che la provincia sia ricostruita storicamente.

---

## 1. Inventario

| File (`data/history/research/`) | Record | Affermazioni | Entità |
|---|---:|---:|---:|
| `census_1444_africa.json` | 516 | 88 | 50 |
| `census_1444_asia.json` | 105 | 42 | 32 |
| `census_1444_europe.json` | 20 | 9 | 7 |
| `census_1444_mesoamerica.json` | 181 | 39 | 23 |
| `census_1444_north_america.json` | 81 | 43 | 26 |
| `census_1444_oceania.json` | 92 | 25 | 19 |
| `census_1444_remote.json` | 15 | 2 | 2 |
| `census_1444_south_america.json` | 207 | 44 | 35 |
| **Totale** | **1.217** | **292** | **194** |

- I file usano lo schema `aeternum-research/1` della Fase 5.1 con la sezione facoltativa `census`.
- Ogni record ha per chiave l'id stabile della provincia sulla mappa del mondo.
- I record sono ordinati per id e serializzati in forma canonica (chiavi ordinate, rientro di due spazi).
- Lo script `node scripts/history/census_1444.js --check` rigenera i file e verifica che siano identici byte per byte. Con `--write` li crea e rifiuta di sovrascriverli.

### 1.1 Campi di ogni record

- Identificazione: id e nome di gioco. Le varianti di nome non sono state aggiunte, perché nessuna è documentata nelle fonti lette.
- Geografia:
  - continente, macroarea e sottoarea di `regions.json`;
  - area di ricerca della Fase 5.1;
  - paese moderno di riferimento, superficie e accesso al mare.
- Stato nel dataset 1444 (Fase 2.5): attribuzione, regola, confidenza, lacuna e rivendicazioni di nazioni del gioco.
- Valutazione:
  - classificazioni e alternative;
  - presenza umana, precisione geografica e confidenza;
  - controversia.
- Lavoro da fare e stato: ricerca necessaria, lacune, stato di revisione, storia delle revisioni e note.

## 2. Metodo

1. **Audit.**
   - In `data/campaigns/world_1444/campaign.json` le province sono 2.934; quelle senza `owner` sono **esattamente 1.217**, come dice la roadmap. Il conteggio è stato riconciliato per id e non ci sono state differenze da spiegare.
   - Il test `P52_01` lo ricontrolla a ogni esecuzione.
2. **Fonte dei dati: il dataset della Fase 2.5.**
   - Contiene le 663 regole di `data/history/1444/territory.json` (249 usate dalle province censite) e le 184 popolazioni di `peoples.json`.
   - Ogni coppia regola–popolazione è diventata un'affermazione `draft` del livello di ricerca:
     - categoria epistemica `reconstruction`;
     - confidenza al massimo `medium`;
     - fonte: la revisione di Wikipedia citata dalla Fase 2.5, con `oldid`.
   - La Fase 2.5 aveva citato le fonti per titolo e revisione senza confrontarle con ogni affermazione; le affermazioni lo dichiarano nelle note.
3. **Lettura delle fonti delle province «disabitate».**
   - Ho letto le 17 revisioni citate per le 40 province che la Fase 2.5 marca come disabitate, oltre a Pitcairn.
   - L'esito è nella tabella §5: 5 confermate, 35 non confermate.
   - Queste letture sono dell'assistente (`assistant:claude`): portano i record a `researching`, mai ad `approved_for_integration`.
4. **Classificazione.** È stata fatta solo con quello che le prove sostengono:
   - province con popolazioni nominate → F;
   - assenza affermata da una fonte → G;
   - tutto il resto → H.
   Nessuna popolazione è stata trasformata in uno Stato. Le organizzazioni citate nelle note della Fase 2.5 sono segnalate come candidate (§6), non classificate.
5. **Controllo.**
   - `aeternum_validate` applica le regole a ogni record.
   - I test `ProvinceCensus52.*` verificano la copertura, le regole e il determinismo.
   - In CI, `scripts/check_research_history.sh` confronta i file con il commit di base e blocca cancellazioni e modifiche silenziose.

### 2.1 Geografia

- Continente, macroarea e sottoarea vengono da `data/history/1444/regions.json`, la stessa fonte usata dal gioco. Le liste esplicite di province prevalgono sui paesi; tra le due non ci sono conflitti.
- Il campo `continent_id` della mappa non è stato usato. Riflette lo Stato moderno sovrano e in 34 casi colloca il territorio sul continente sbagliato (per esempio la Guyana francese in Europa).
- Le 32 province russe senza un paese corrispondente sono collocate dalle liste esplicite di `regions.json`.
- Le macroaree `mesoamerica` e `north_america` appartengono entrambe al continente America settentrionale. `remote` (Antartide e isole remote) è un continente a sé.
- Le aree di ricerca sono le 13 della Fase 5.1. Restano fuori 45 province: 20 dell'Europa orientale, 11 dell'Anatolia e del Levante e 14 isole remote; le Svalbard sono assegnate all'area artica. Vedi §7.

## 3. Risultati quantitativi

### 3.1 Totale e continenti (punti 1–2)

| Continente | Province |
|---|---:|
| Africa | 516 |
| America settentrionale (con Mesoamerica e Caraibi) | 262 |
| America meridionale | 207 |
| Asia | 105 |
| Oceania | 92 |
| Europa | 20 |
| Antartide e isole remote | 15 |
| **Totale censito** | **1.217** |

Superficie complessiva: circa 99,7 milioni di km² (dalla mappa). 533 province hanno accesso al mare.

### 3.2 Macroaree e sottoaree (punto 3)

| Continente | Macroarea | Sottoarea | Province | F | G | H |
|---|---|---|---:|---:|---:|---:|
| africa | africa | africa_centrale | 71 | 69 | 2 | 0 |
| africa | africa | africa_meridionale | 50 | 50 | 0 | 0 |
| africa | africa | africa_occidentale | 104 | 104 | 0 | 0 |
| africa | africa | africa_orientale | 69 | 69 | 0 | 0 |
| africa | africa | corno | 8 | 8 | 0 | 0 |
| africa | africa | egitto_nubia | 14 | 14 | 0 | 0 |
| africa | africa | grandi_laghi | 86 | 86 | 0 | 0 |
| africa | africa | maghreb | 28 | 28 | 0 | 0 |
| africa | africa | oceano_indiano_africano | 27 | 24 | 1 | 2 |
| africa | africa | sahel | 59 | 59 | 0 | 0 |
| antarctica_and_remote_islands | remote | remote | 15 | 0 | 0 | 15 |
| asia | asia | anatolia_levante | 11 | 11 | 0 | 0 |
| asia | asia | cina_tibet_mongolia | 3 | 3 | 0 | 0 |
| asia | asia | iran_asia_centrale | 8 | 8 | 0 | 0 |
| asia | asia | siberia | 20 | 20 | 0 | 0 |
| asia | asia | subcontinente | 23 | 23 | 0 | 0 |
| asia | asia | sudest_continentale | 1 | 1 | 0 | 0 |
| asia | asia | sudest_marittimo | 39 | 37 | 0 | 2 |
| europe | europe | europa_orientale | 20 | 20 | 0 | 0 |
| north_america | mesoamerica | america_centrale | 80 | 80 | 0 | 0 |
| north_america | mesoamerica | caraibi | 89 | 88 | 0 | 1 |
| north_america | mesoamerica | messico_centrale_meridionale | 12 | 12 | 0 | 0 |
| north_america | north_america | artico_nordamericano | 9 | 9 | 0 | 0 |
| north_america | north_america | messico_settentrionale | 12 | 12 | 0 | 0 |
| north_america | north_america | nord_america | 60 | 59 | 1 | 0 |
| oceania | oceania | australia | 14 | 8 | 0 | 6 |
| oceania | oceania | melanesia | 41 | 41 | 0 | 0 |
| oceania | oceania | micronesia | 7 | 6 | 0 | 1 |
| oceania | oceania | polinesia | 30 | 25 | 0 | 5 |
| south_america | south_america | amazzonia_plata | 62 | 62 | 0 | 0 |
| south_america | south_america | ande | 37 | 36 | 0 | 1 |
| south_america | south_america | caraibi_continentali | 68 | 65 | 0 | 3 |
| south_america | south_america | cono_sud | 40 | 39 | 1 | 0 |

Per area di ricerca della Fase 5.1:

| Area di ricerca | Province | F | G | H | Popolazioni citate | Conf. media | Conf. bassa | Conf. insuff. | Controversie | Rivendicate da nazioni del gioco |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| central_east_africa | 248 | 246 | 2 | 0 | 18 | 5 | 243 | 0 | 0 | 3 |
| west_africa_sahel | 191 | 191 | 0 | 0 | 22 | 8 | 183 | 0 | 0 | 23 |
| mesoamerica_caribbean | 181 | 180 | 0 | 1 | 25 | 13 | 167 | 1 | 0 | 6 |
| rest_of_south_america | 170 | 166 | 1 | 3 | 23 | 51 | 116 | 3 | 0 | 0 |
| oceania | 92 | 80 | 0 | 12 | 15 | 27 | 53 | 12 | 10 | 2 |
| southern_africa_madagascar | 77 | 74 | 1 | 2 | 7 | 3 | 72 | 2 | 0 | 0 |
| north_america | 72 | 71 | 1 | 0 | 23 | 29 | 43 | 0 | 0 | 1 |
| southeast_asia | 40 | 38 | 0 | 2 | 9 | 1 | 37 | 2 | 1 | 7 |
| andes | 37 | 36 | 0 | 1 | 8 | 0 | 36 | 1 | 1 | 5 |
| central_asia_siberia | 28 | 28 | 0 | 0 | 12 | 6 | 22 | 0 | 0 | 18 |
| south_asia | 23 | 23 | 0 | 0 | 7 | 1 | 22 | 0 | 0 | 3 |
| arctic | 10 | 9 | 0 | 1 | 3 | 8 | 1 | 1 | 0 | 1 |
| east_asia | 3 | 3 | 0 | 0 | 3 | 0 | 3 | 0 | 0 | 1 |
| fuori dalle 13 aree | 45 | 31 | 0 | 14 | 8 | 0 | 31 | 14 | 11 | 17 |

«Popolazioni citate» conta le popolazioni distinte; una popolazione può comparire in più aree.

### 3.3 Classificazioni e presenza (punti 4–8)

| # | Misura | Valore | Nota |
|---|---|---:|---|
| 4 | F, abitata senza organizzazione politica identificata | 1.176 | |
| 4 | G, disabitata documentata | 5 | Bermuda, Falkland, Riunione, Annobón, São Tomé e Príncipe |
| 4 | H, non documentata | 36 | elenco in §5 |
| 4 | A–E, organizzazioni politiche | 0 | nessuna affermazione rivista le sostiene (§6) |
| 5 | presenza umana `documented` (localizzata nella provincia) | 0 | le fonti descrivono regioni, non province |
| 5 | presenza `probable` | 1.176 | coincide con F |
| 6 | presenza `insufficient` | 35 | 35 H rivisti |
| 6 | presenza `not_verified` | 1 | Pitcairn, non rivisto |
| 6 | presenza `absence_documented` | 5 | coincide con G |
| 7 | province con organizzazione politica identificata | 0 | |
| 8 | province con più forme di autorità (classificazioni multiple) | 0 | |
| 8 | province con una lettura alternativa conservata | 36 | 35 «disabitata» della Fase 2.5 diventate H, 1 Pitcairn |

**Le categorie possono sovrapporsi.** In questi dati nessuna provincia ne ha più di una, perciò F + G + H = 1.217. Le alternative si contano a parte e non si sommano alle classificazioni.

### 3.4 Controversie, ricerca e confidenza (punti 9–12)

| # | Misura | Valore |
|---|---|---:|
| 9 | province con controversia aperta | 23 |
| 10 | record con ricerca ulteriore richiesta (`research_needs`) | 1.217 |
| 11 | confidenza `medium` / `low` / `insufficient` | 152 / 1.029 / 36 |
| 12 | stato `draft` / `researching` / altri | 1.177 / 40 / 0 |

Le 23 controversie riguardano:

- 11 province della frontiera contesa della steppa pontica (Belgorod, Tambov, Voronež e 8 oblast ucraine), marcate `contested_frontier` dalla Fase 2.5;
- Galápagos, Spratly, le 6 province della regola Norfolk/Macquarie e le 4 isole subantartiche neozelandesi, dove le fonti lette riferiscono insediamenti o visite precedenti.

La confidenza non è l'approvazione: nessun record è `approved_for_integration`. Lo stato di revisione e la confidenza sono campi separati.

### 3.5 Fonti e lingue (punti 13–14)

| # | Misura | Valore |
|---|---|---|
| 13 | lingue delle fonti | **solo inglese**: 292 affermazioni su 292 citano Wikipedia in inglese (220 revisioni distinte) |
| 13 | fonti primarie, accademiche o in lingue dell'area | 0 |
| 14 | province senza fonti adeguate | **tutte le 1.217** in senso stretto: ognuna dipende da un'unica fonte enciclopedica terziaria; le 36 H non hanno nemmeno quella |

Una revisione di Wikipedia citata con `oldid` è una provenienza verificabile: chiunque può rileggerla. Non è una fonte adeguata per approvare una classificazione. Le risorse candidate della Fase 5.1 (Seshat, D-PLACE, Ethnographic Atlas, cartografia storica) non sono state importate, perché nessuna è approvata e per Seshat la licenza resta da decidere.

### 3.6 Lingue necessarie per area

| Area | Lingue delle fonti da cercare (non consultate) |
|---|---|
| Africa occidentale e Sahel | arabo (cronache, manoscritti di Timbuctù), ajami hausa e fulfulde, portoghese, francese (storiografia coloniale e post-coloniale), tradizioni orali pubblicate |
| Africa centrale e orientale | portoghese, arabo, swahili, ge'ez e amarico, francese, inglese accademico |
| Africa meridionale e Madagascar | portoghese, malgascio, arabo, olandese per le fonti successive |
| Mesoamerica e Caraibi | spagnolo, nahuatl, maya yucateco (Chilam Balam), taíno (solo da fonti spagnole) |
| Ande | spagnolo, quechua, aymara |
| Resto del Sud America | spagnolo, portoghese, tupi, guaraní |
| America settentrionale e Artico | inglese, francese, spagnolo, fonti archeologiche, tradizioni orali delle nazioni indigene (con i principi CARE) |
| Asia sudorientale | malese (hikayat), giavanese, cinese (annali Ming), portoghese, olandese |
| Asia meridionale | persiano, sanscrito, tamil, inglese accademico |
| Asia centrale e Siberia | russo, persiano, chagatai, cinese, mongolo |
| Asia orientale | cinese, tibetano, mongolo |
| Oceania | inglese, francese, māori, lingue polinesiane (genealogie orali, con i principi CARE), archeologia |
| Europa orientale e Anatolia (fuori dalle 13 aree) | russo, ucraino, polacco, turco ottomano, tataro |

## 4. Le province disabitate

Le 40 province marcate «disabitate» dalla Fase 2.5 usano 17 regole. Ho letto la revisione citata da ognuna.

| Regola | Province | Esito | Motivo |
|---|---|---|---|
| bermuda | 1 | G | «When discovered, Bermuda was uninhabited by humans» |
| flk_falkland_islands | 1 | G | «believed to have been uninhabited prior to European discovery» |
| fra_la_reunion | 1 | G | «Réunion was an uninhabited island» |
| gnq_annobon | 1 | G | «apparently uninhabited until colonized under the Portuguese from 1474» |
| region.stp | 1 | G | «uninhabited until Portuguese explorers … discovered them» (1470) |
| cayman_islands | 1 | H | la fonte dice solo che non sono state trovate prove di occupazione |
| ecu_galapagos | 1 | H, controversia | la fonte dice che la questione è dibattuta |
| aus_macquarie_island | 6 | H, controversia | la fonte è l'articolo su Norfolk e riferisce un insediamento polinesiano del XIII–XIV secolo |
| nzl_auckland_islands | 4 | H, controversia | la fonte riferisce tracce polinesiane sull'isola Enderby |
| spratly_is | 1 | H, controversia | la fonte riporta una rivendicazione del sultano di Sulu sui Moro |
| ata_antarctica | 13 | H, da rivedere | la fonte è la voce generica «Uninhabited island» e non tratta nessuna delle 13 province; la nota della Fase 2.5 parla di Capo Verde |
| mauritius | 2 | H, da rivedere | la fonte è l'articolo su Mauritius: non afferma l'assenza di abitanti e non tratta le Seychelles |
| nor_svalbard | 2 | H, da rivedere | la fonte è l'articolo sulle Svalbard: non tratta lo stato prima della scoperta né l'isola Bouvet |
| chn_paracel_islands | 1 | H, da rivedere | la fonte non tratta la presenza umana prima dell'età moderna |
| col_san_andres_y_providencia | 2 | H, da rivedere | la fonte non tratta il periodo precoloniale |
| united_states_minor_outlying_islands | 1 | H, da rivedere | la fonte parla solo dell'assenza di una popolazione indigena in età moderna |
| ven_venezuela_ven_99 | 1 | H, da rivedere | la fonte è la voce generale sul Venezuela e non tratta questa provincia |

A queste si aggiunge Pitcairn: regola `uncertain` senza popolazioni, quindi H. La sua fonte non è stata letta in questa fase (presenza `not_verified`).

**Nessuna di queste province è stata dichiarata disabitata solo perché mancano fonti.** La proposta della Fase 2.5 resta come alternativa (`alternatives`) nelle 35 province rimaste H.

## 5. Province non documentate (H)

36 in tutto:

- Mauritius, Seychelles, Paracel, Spratly, Cayman;
- Ashmore e Cartier, Lord Howe, Macquarie, Isole del Mar dei Coralli, Territori australiani dell'Oceano Indiano, Norfolk;
- Antipodi, Auckland, Campbell, Kermadec;
- Pitcairn, Isole minori esterne degli Stati Uniti;
- Antartide (2 province), Crozet, Kerguelen, Isole Sparse, Saint-Paul e Nuova Amsterdam, Territorio britannico dell'Oceano Indiano, Clipperton, Capo Verde (Barlavento e Sotavento), Heard e McDonald, Sant'Elena, Georgia del Sud;
- Bouvet, Svalbard;
- San Andrés e Providencia, la provincia aggregata della Colombia, Galápagos, le dipendenze federali del Venezuela.

Ognuna ha il campo `gaps`, che dice che cosa manca, e `research_needs`, che dice che cosa cercare.

## 6. Candidature per le categorie A–E

Le note della Fase 2.5 e i nomi delle regole citano organizzazioni politiche. Restano tutte in F, finché un'affermazione su un'entità del tipo giusto non viene scritta e rivista nelle fasi successive.

| Province | Regola della Fase 2.5 | Organizzazione citata nelle note o nelle fonti | Categoria candidata |
|---|---|---|---|
| mex_campeche, mex_quintana_roo, mex_yucatan | `fragmented` | kuchkabal yucatechi dopo Mayapán (Mani, Sotuta) | B o E |
| nga_kebbi, nga_sokoto, nga_zamfara | `uncertain` | Stati hausa | A o B |
| zwe_manicaland, zwe_masvingo, zwe_midlands, zwe_matabeleland_* | `uncertain` | Grande Zimbabwe, Mutapa, Torwa | B |
| per_cajamarca | `uncertain` | regione andina prima della conquista inca | B o C |
| lby_* (7), mrt_* (4) | `uncertain` | Fezzan, confederazioni sahariane | C o E |
| chn_qinghai, idn_nusa_tenggara_*, rus_mordovia, rus_penza | `tributary_peoples` | popolazioni tributarie di Stati vicini | E o F |
| 11 province della steppa pontica | `contested_frontier` | Orda d'Oro e frontiera della Lituania | E, controversia |
| sau_asir, sau_jizan, sau_najran, omn_dhofar | `uncertain` | autorità tribali e regionali | C o E |

Questi nomi vengono dalle note già presenti nel repository e da conoscenze generali. **Non sono stati verificati** su fonti in questa fase e non entrano nei dati come classificazioni.

## 7. Priorità di ricerca per le fasi 5.4–5.8 (proposta)

La roadmap non definisce ancora il contenuto delle fasi 5.4–5.8. La divisione che segue è una proposta da approvare; nessuna di queste ricostruzioni è stata iniziata.

| Fase proposta | Aree | Province | Priorità | Motivo |
|---|---|---:|---|---|
| 5.4 | Mesoamerica e Caraibi, Ande | 218 | alta | candidature B/E documentate da fonti ricche (Maya, regione andina); vicinanza a Stati del gioco |
| 5.5 | Africa occidentale e Sahel, Africa centrale e orientale | 439 | alta | la quota più grande delle province, 26 rivendicazioni del gioco, candidature A/B (Stati hausa, Kanem-Bornu); servono fonti in arabo e portoghese |
| 5.6 | Africa meridionale e Madagascar, Asia sudorientale, meridionale, orientale, centrale e Siberia | 171 | media | candidature B (Mutapa) e tributarie; 29 rivendicazioni del gioco |
| 5.7 | America settentrionale, Artico, resto del Sud America | 252 | media | popolazioni ben identificate, organizzazioni soprattutto C e D; servono i principi CARE |
| 5.8 | Oceania, isole remote, frontiere fuori dalle 13 aree | 137 | bassa per la politica, alta per la presenza | 35 H da risolvere, 23 controversie; l'Europa orientale e l'Anatolia richiedono un'area di ricerca nuova |

I totali per fase sommano a 1.217.
