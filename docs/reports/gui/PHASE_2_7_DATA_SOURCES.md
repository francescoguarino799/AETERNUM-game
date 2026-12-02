# Fase 2.7 — fonti per popolazione, cultura, religione e uso del suolo

10 novembre 2026. Nessun dataset è stato integrato in questa fase. Questo documento separa ciò che è verificato da ciò
che non lo è.

## 1. HYDE 3.3 (il file già nel repository)

| Campo | Valore |
|---|---|
| File nel repository | `data/world/agriculture/hyde33_1444.json`: per ogni provincia di AETERNUM superficie, coltivi, riso, popolazione totale e rurale. Il campo `_doc` del file lo dichiara «derivato da HYDE 3.3, modificato» |
| Nome | History Database of the Global Environment 3.3 |
| Autore, istituzione | Kees Klein Goldewijk (Utrecht University); contributore Arthur Beusen (Utrecht University / PBL) |
| Versione | 3.3, versione del deposito 1.0; pubblicata nel 2024 da Utrecht University – Yoda; nuova versione di HYDE 3.2 (DOI 10.17026/dans-25g-gez3) |
| Periodo | dal 10.000 a.C. al 2023 d.C.; prima del 1700 un raster ogni 100 anni |
| Risoluzione | 5 minuti d'arco (circa 85 km² all'equatore), griglie ESRI ASCII |
| Licenza | **CC BY 4.0** (SPDX `cc-by-4.0`, https://creativecommons.org/licenses/by/4.0/legalcode), più «Open – freely retrievable». Letta il 10 novembre 2026 sui metadati del DOI 10.24416/UU01-94FNH0 nel registro DataCite (`api.datacite.org/dois/10.24416/UU01-94FNH0`), cioè la registrazione depositata dall'editore |
| Pagina dell'editore | https://public.yoda.uu.nl/geo/UU01/94FNH0.html: **non letta**, è protetta da un controllo anti-bot (Anubis) che non è stato aggirato |
| Distribuzione | griglie scaricabili dal repository Yoda; nel progetto c'è solo la tabella derivata (nessun raster) |
| Attribuzione | citazione del dataset (Klein Goldewijk, K., Beusen, A., *History Database of the Global Environment 3.3*, Utrecht University, DOI 10.24416/UU01-94FNH0) e del metodo (Klein Goldewijk et al. 2017, *Earth System Science Data* 9, 927–953, DOI 10.5194/essd-9-927-2017); indicazione delle modifiche, come chiede la CC BY 4.0 |
| Trasformazioni nel repository | `tools/validation/hyde_provinces.py`: interpolazione lineare fra i raster del 1400 e del 1500; ridistribuzione per **intersezione d'area** (3×3 sottocelle per cella, riempimento dei poligoni delle province; nessuna assegnazione per centroide); rapporto di qualità nel file (il rapporto fra area HYDE e area della provincia è fra 0,97 e 1,04 per il 98 % delle province; lo 0,064 % della popolazione mondiale cade fuori dalle province) |
| Natura dei valori | **stime modellate**, non censimenti: popolazione storica per paese ripartita su dati di uso del suolo. Fuori dall'Europa e prima del 1500 l'incertezza è alta. Il valore di una provincia piccola dipende da poche celle |
| Compatibilità con AETERNUM (MIT) | la CC BY 4.0 permette ridistribuzione e modifica, anche commerciale, con attribuzione: compatibile, purché i dati restino sotto la loro licenza e siano attribuiti |
| **Decisione** | **Utilizzabile con limitazioni.** Non integrato in questa fase: il registro del progetto (`docs/validation/OPEN_SOURCE_REGISTER.md`) chiede che la pagina dell'editore sia riletta da una persona prima dell'uso, e qui è stato possibile leggere solo i metadati DataCite. Proposta per una fase successiva: una riga «Popolazione stimata (HYDE 3.3, modello, 1444 interpolato)» nel pannello della provincia, con l'ordine di grandezza e non le unità, e una nota sull'incertezza. Nessuna mappa demografica |

## 2. Altre fonti valutate

| Dataset | Autore, istituzione | Versione e periodo | Risoluzione | Licenza (dove letta) | Limiti | Decisione |
|---|---|---|---|---|---|---|
| Maddison Project Database | Bolt, van Zanden; Groningen Growth and Development Centre | 2023 (pubblicata nel 2024); dall'anno 1 al 2022 | paesi moderni (169) e regioni aggregate, valori a intervalli irregolari prima del 1820 | CC BY 4.0 (pagina del rilascio GGDC e record DataverseNL) | confini di oggi, non Stati del 1444; nessun dato per provincia | **Soltanto riferimento di ricerca** (controllo di ordini di grandezza) |
| Seshat: Global History Databank | Turchin et al., Seshat project | dati pubblici dal Neolitico all'età moderna | sistemi politici (policy), non territori | **CC BY-NC-SA** (accordo d'uso del sito Seshat). Un mirror su GitHub dichiara CC0 in contraddizione: vale il sito | la clausola NonCommercial non è compatibile con la ridistribuzione libera della licenza MIT di AETERNUM | **Non utilizzabile** (consultabile per ricerca) |
| Glottolog | Hammarström, Forkel, Haspelmath, Bank; MPI | 5.x | un punto per lingua, posizioni di oggi | CC BY 4.0 (pagina dei crediti di Glottolog) | lingue moderne come punti, non aree, e non nel 1444 | **Soltanto riferimento di ricerca**; non adatto a una mappa culturale storica |
| D-PLACE | collezione di dataset di società | vari | società etnografiche, per lo più XIX–XX secolo | licenza **per singolo dataset** (alcuni CC BY 4.0); nessuna licenza unica trovata | periodo sbagliato per il 1444 | **Soltanto riferimento di ricerca** |
| McEvedy & Jones, *Atlas of World Population History* (1978) | libro | antichità–1975 | paesi e regioni | protetto da diritto d'autore | non ridistribuibile | **Soltanto riferimento di ricerca** |
| World Religion Database, Ethnologue | editori commerciali | moderni | paesi | commerciale | non ridistribuibili, e moderni | **Non utilizzabile** |
| Natural Earth | comunità Natural Earth | moderno | vettoriale | pubblico dominio | già usato per la geografia; nessun dato culturale o religioso del 1444 | già in uso per la geografia, **non utilizzabile** per cultura o religione |

## 3. Conclusione

- **Popolazione**: esiste una fonte con licenza aperta e metodo documentato (HYDE 3.3), già aggregata sulle province per
  intersezione d'area. È **utilizzabile con limitazioni** e attende la rilettura della pagina dell'editore da parte di
  un manutentore. In questa fase non è integrata.
- **Cultura e religione per provincia nel 1444**: nessuna fonte aperta, storica e con un metodo adatto è stata trovata.
  I campi restano vuoti; il pannello della provincia lo dice. Nessuna mappa culturale o religiosa per provincia.
- **Uso del suolo**: coltivi e riso di HYDE 3.3, con gli stessi limiti della popolazione; non integrati.
- `THIRD_PARTY.md` e `ASSETS_LICENSES.md` **non cambiano**: nessun nuovo dataset entra nel gioco.
