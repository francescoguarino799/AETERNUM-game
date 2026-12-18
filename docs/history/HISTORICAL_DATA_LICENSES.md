# Licenze dei dati storici

Fase 5.1, 16 dicembre 2026. Questo documento applica ai dati storici il sistema di licenze già descritto in [../data-sources-and-licensing.md](../data-sources-and-licensing.md) §1–§3 (cinque livelli di licenza, stati `verified_compatible`, `verified_incompatible`, `pending_review`, `unknown`). Non lo sostituisce.

**Questo documento non è un parere legale.** Le verifiche sono note di ricerca da confermare da una persona prima di ogni uso.

---

## 1. Tre usi distinti

| Uso | Che cosa si fa | Che cosa serve |
|---|---|---|
| **Consultazione** | leggere una fonte per capire, trovare bibliografia, controllare | accesso lecito; nessuna licenza aperta |
| **Uso di informazioni** | ricavare un fatto (una data, un nome, l'esistenza di un'entità) e scriverlo con parole e struttura proprie | citazione; i fatti non sono protetti dal diritto d'autore, la selezione e la forma espressiva sì |
| **Incorporazione di materiale** | copiare nel progetto testo, geometrie, tabelle, immagini, dataset o loro parti sostanziali | licenza verificata compatibile con la distribuzione di AETERNUM, con i suoi obblighi |

Note:

- Ricostruire sistematicamente un'opera protetta (per esempio ridisegnare tutte le carte di un atlante) è incorporazione anche se nessun file viene copiato. Il caso è già stato applicato a Euratlas (`verified_incompatible`, la licenza vieta di ricostruire l'atlante).
- Nell'Unione europea le banche dati possono avere anche un diritto *sui generis* sull'estrazione di parti sostanziali, indipendente dal diritto d'autore sui contenuti.
- L'affermazione storica dichiara l'incorporazione con `incorporates_material: true`; in quel caso il validatore richiede che ogni fonte citata sia `verified_compatible` (`research.unlicensed_material`).

---

## 2. Categorie di licenza

| Categoria | Consultazione | Uso di informazioni | Incorporazione | Obblighi |
|---|---|---|---|---|
| Pubblico dominio | sì | sì | sì | nessuno legale; citazione per correttezza; attenzione a riproduzioni con diritti propri (fotografie, edizioni critiche) |
| CC0 | sì | sì | sì | nessuno |
| CC BY | sì | sì | sì | attribuzione, link alla licenza, indicazione delle modifiche |
| CC BY-SA | sì | sì | solo se il materiale derivato può essere distribuito con la stessa licenza | attribuzione e share-alike sul materiale derivato; decisione del proprietario richiesta |
| CC BY-NC | sì | sì (citando) | **no**, finché la distribuzione di AETERNUM non è dichiarata non commerciale in modo compatibile | — |
| CC BY-ND | sì | sì (citando) | **no** per materiale modificato (tagliare un'area o cambiare formato può essere una modifica) | — |
| Proprietaria | secondo i termini | sì (citando) | solo con permesso scritto registrato | quelli del permesso |
| Licenza non dichiarata | sì | sì (citando) | **no**: in assenza di licenza valgono tutti i diritti riservati | — |
| Licenza sconosciuta | sì | sì (citando) | **no** | — |

Regola: **una licenza sconosciuta non autorizza l'incorporazione.** Nel registro macchina corrisponde allo stato `unknown`, che l'interfaccia e il validatore trattano come non utilizzabile per il materiale.

I fatti restano citabili da qualsiasi fonte consultata lecitamente, ma una fonte con termini che limitano l'uso dei suoi dati (per esempio una banca dati con licenza d'uso accademica) si tratta come solo consultazione finché un revisore non decide diversamente.

---

## 3. Stato attuale

### 3.1 Materiale storico incorporato

Nessun materiale storico nuovo è stato incorporato nella Fase 5.1. Il materiale già nel progetto è quello descritto in [../data-sources-and-licensing.md](../data-sources-and-licensing.md) §9 e in [../history.md](../history.md):

- dati strutturati da Wikidata (CC0);
- nessun testo di Wikipedia copiato: dalle voci sono stati ricavati fatti con citazione di titolo e revisione (`data/history/1444/citations.json`);
- geometrie da Natural Earth (pubblico dominio), non storiche;
- stemmi con attribuzione propria ([../heraldry.md](../heraldry.md), `assets/heraldry/ATTRIBUTION.md`).

### 3.2 Informazioni usate

Nessuna nuova informazione storica è entrata nel gioco nella Fase 5.1.

### 3.3 Risorse consultate nella Fase 5.1

Consultate solo nel senso di questo documento: individuate e controllate per licenza e condizioni d'uso tramite ricerca web, senza scaricare dati e senza leggerne i contenuti storici. Nessuna è stata aggiunta al registro macchina.

---

## 4. Licenze controllate nella Fase 5.1

Tutte le righe derivano da **estratti di ricerca web** del 15–16 dicembre 2026 (`assistant:claude`). I termini integrali non sono stati letti: ogni voce va confermata da una persona, con citazione esatta, prima di entrare nel registro.

| Risorsa | Condizioni trovate | Esito per AETERNUM |
|---|---|---|
| Glottolog | CC BY 4.0; Zenodo doi:10.5281/zenodo.596479 | candidato all'incorporazione con attribuzione, dopo conferma |
| WALS | CC BY 4.0 (conferme secondarie, termini del sito non letti) | candidato, dopo conferma |
| D-PLACE (repository CLDF) | CC BY-NC 4.0 | consultazione; incorporazione esclusa |
| Seshat Global History Databank | pagina di registrazione attuale: dati pubblici CC BY-NC-SA, uso commerciale vietato; la copia GitHub ha un file CC0 in contrasto con la pagina; un rapporto del 2017 citava una licenza CC BY | **discrepanza con il registro**, che riporta CC BY-SA 4.0 (`pending_review`): lo stato non è stato cambiato in questa fase; da rivedere prima di qualsiasi uso |
| World Historical Gazetteer | pagina delle licenze: contenuti «CC BY 4.0 Non-Commercial» salvo diversa indicazione (dicitura contraddittoria); dataset pubblici CC BY 4.0; codice GPL-3.0 | resta `unknown` nel registro; licenza per dataset |
| CHGIS (Harvard / Fudan) | libero per ricerca accademica; vietati uso commerciale, rivendita e redistribuzione (EULA V6, Harvard Dataverse doi:10.7910/DVN/FDLFJ3) | consultazione; incorporazione esclusa |
| CBDB | ramo accademico CC BY-NC-SA 4.0 con limiti; licenza commerciale esclusiva a una società terza | consultazione; incorporazione esclusa |
| Native Land Digital | FAQ: uso educativo e non commerciale con attribuzione, non per usi legali; documentazione API: CC0 ma «non per scopi accademici o legali» | termini contraddittori; solo orientamento |
| Te Ara | testo CC BY-NC 3.0 NZ; immagini con licenze varie | consultazione; incorporazione esclusa |
| *Handbook of South American Indians* (BAE Bulletin 143) | repository Smithsonian: «No Copyright – United States» | etichetta del repository, non determinazione legale; consultazione; eventuale uso da valutare |
| DINAA (Open Context) | pagina del progetto: pubblico dominio con richiesta di citazione; campo licenza non confermato | candidato per inferenze, dopo conferma |
| tDAR | contributi predefiniti in CC BY 3.0 salvo diversa indicazione del depositante; obbligo di citazione e di indicare la licenza nella redistribuzione | voce per voce |
| Endangered Archives Programme | materiale protetto online in CC BY-NC; diritti ai proprietari | consultazione |
| G. Wade, *Southeast Asia in the Ming Shi-lu* (NUS Press) | accesso aperto, nessuna licenza esplicita trovata | consultazione e uso di informazioni; incorporazione esclusa |
| J. E. Schwartzberg, *A Historical Atlas of South Asia* (DSAL) | uso didattico; riproduzione solo con permesso scritto | consultazione; incorporazione esclusa |
| AIATSIS, *Map of Indigenous Australia* | © AIATSIS; nessuna riproduzione senza permesso; nessun dato GIS fornito | consultazione; incorporazione esclusa |
| UNESCO, *General History of Africa*, vol. IV; *History of Civilizations of Central Asia*, vol. IV | nessuna licenza aperta trovata; non integralmente online | consultazione |
| Codex Mendoza, Digital Bodleian | immagini CC BY-NC 4.0 secondo un record IIIF che rimanda ai termini Digital Bodleian; una copia su Wikimedia Commons è marcata CC BY 4.0 (caricamento di terzi) | consultazione; incorporazione esclusa finché non si leggono i termini Bodleian |
| Mediateca INAH | nessuna licenza generale trovata; permessi caso per caso con crediti obbligatori | consultazione |
| Annali della dinastia Joseon (sillok.history.go.kr) | termini del sito non trovati; un dataset derivato su data.go.kr è in licenza KOGL tipo 1 (attribuzione) | consultazione; il dataset derivato è candidato dopo conferma |
| Open Khipu Repository | licenza non trovata negli estratti (Zenodo, GitHub) | consultazione; da verificare sul repository |
| Pacific Manuscripts Bureau | condizioni per titolo, decise dai proprietari; titoli a accesso ristretto non riproducibili | consultazione |

---

## 5. Prima di incorporare qualsiasi dato storico

1. Leggere i termini integrali sulla pagina ufficiale e citarli parola per parola in `license.evidence`.
2. Registrare la fonte in `data/sources/registry.json` con stato `pending_review`.
3. Far verificare la licenza a una persona (`github:` o `person:`); solo allora `verified_compatible`.
4. Applicare gli obblighi (attribuzione, share-alike) nel file `ATTRIBUTION` pertinente.
5. Dichiarare `incorporates_material: true` nelle affermazioni storiche che usano il materiale.
6. Per dati su comunità indigene, controllare anche i protocolli delle comunità e delle istituzioni che li custodiscono, oltre alla licenza.
