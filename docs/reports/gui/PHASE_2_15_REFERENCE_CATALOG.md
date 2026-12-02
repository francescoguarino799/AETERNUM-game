# Fase 2.15 — Catalogo dei riferimenti

I riferimenti servono a **decidere** (convenzioni cartografiche, gerarchia, ornamento), non a essere copiati. Nessuna
immagine elencata qui è entrata nel gioco in questa fase. Ogni voce ha la sua licenza letta dal record dell'istituzione,
non dedotta.

## 1. Rijksmuseum (Amsterdam)

Letti dai record Linked Art (`id.rijksmuseum.nl`). Per tutti: immagine con marchio **Public Domain**, dati **CC0**.

| # | Oggetto | Autore, data, tecnica | Che cosa insegna | Pagina |
|---|---|---|---|---|
| R1 | BI-1934-1775, album di cartigli e ornamenti di Ortelius | 1570–1606, incisione | cartigli: l'ornamento racchiude un testo e non riempie spazio vuoto | https://www.rijksmuseum.nl/nl/collectie/object/BI-1934-1775--671e1da4e07ff321d00b2f7aca51af4f |
| R2 | NG-501-39, costa francese presso La Rochelle, Ré e Oléron | Mercator / Janssonius / Hondius, 1600–1650, incisione colorata | tre rose dei venti: la rosa è uno strumento di orientamento, una per area, in un angolo libero | https://www.rijksmuseum.nl/nl/collectie/object/NG-501-39--62f426c53f6e4e00a7a4df94781eadb7 |
| R3 | RP-P-OB-80.760, contea di Moers e Renania | Joannes e Gerardus Mercator, 1591–1595, incisione | gerarchia dei nomi: maiuscole spaziate per le regioni, minuscolo per i luoghi; fiumi sottili e continui | https://www.rijksmuseum.nl/nl/collectie/object/RP-P-OB-80.760--56327b5be390a5a4f4ae5dd746c15152 |
| R4 | RP-P-AO-19B-35, ducati di Brabante, Jülich e Clèves | Gerardus Mercator, 1585–1595, incisione | il reticolo dei gradi corre solo sul bordo; la carta non è riempita di linee | https://www.rijksmuseum.nl/nl/collectie/object/RP-P-AO-19B-35--402f34d4a712042fb973397595aebe15 |
| R5 | NG-501-31, carta nautica a ovest dell'Irlanda | Hendrick Doncker, 1658 (ristampa 1670), colorata a mano | due rose dei venti e un cartiglio: l'ornamento si concentra in pochi punti | https://www.rijksmuseum.nl/nl/collectie/object/NG-501-31--8a497b97099ed3045b2da7745e1879ed |
| R6 | NG-501-12, provincia di Utrecht | Willem Jansz. Blaeu, 1630, colorata a mano | colore a mano per aree e confini, carta lasciata chiara: i colori sono pochi e tenui | https://www.rijksmuseum.nl/nl/collectie/object/NG-501-12--b50f00a2a734788df0b2a389d1738e70 |

**Limite.** Nessuna carta portolanica e nessuna carta del Quattrocento nelle ricerche fatte: le carte sopra sono di
cento-duecento anni dopo il 1444. Valgono come convenzioni del mestiere, non come fonte d'epoca.

## 2. The Metropolitan Museum of Art (New York)

| # | Oggetto | Dati | Licenza | Pagina |
|---|---|---|---|---|
| M1 | *Tughra of Sultan Süleiman the Magnificent* | ca. 1555–60, numero 38.149.1, Islamic Art | `isPublicDomain: true` (Open Access) | https://www.metmuseum.org/art/collection/search/449533 |
| M2 | *Tughra of Sultan Süleiman the Magnificent* (seconda) | ca. 1555–60, numero 38.149.2 | `isPublicDomain: true` | https://www.metmuseum.org/art/collection/search/449534 |

I record sono quelli scaricati nella fase 2.12 (`artifacts/phase-2.12/sources/met/object_449533.json`, `object_449534.json`).
Servono come riferimento per la calligrafia ottomana; non sono usati come stemma.

**Limite.** In questa fase la ricerca dell'API del Met risponde HTTP 410 (Gone). Una prova con un User-Agent da browser
è stata bloccata dalle regole di sicurezza della sessione come accesso non autorizzato e **non è stata ripetuta né
aggirata**. Nessun altro oggetto del Met è stato aggiunto.

## 3. Europa Universalis IV (Paradox)

Solo **principi di progetto**, osservati e scritti a parole. Nessuna schermata, icona, texture, carattere o impaginazione
di EU4 è nel repository o nel gioco, e nessuna è stata scaricata. La roadmap dice già «non imitare EU4»
(`docs/audit/DEVELOPMENT_ROADMAP.md`).

| Principio | Che cosa ne prende AETERNUM | Che cosa evita |
|---|---|---|
| La mappa è la scena principale; l'interfaccia sta sui bordi | barra in alto, colonna di sinistra, selettore delle mappe a destra | pannelli che coprono il centro della mappa |
| Una modalità di mappa risponde a una domanda | politica, fisica, economia, religione, evoluzione, ciascuna con legenda | mescolare più temi in una sola mappa |
| Le cifre dello Stato sempre visibili in alto | tesoro, stabilità, eserciti, guerre nella barra | — |
| — | — | il cuoio, il legno e il metallo in rilievo delle cornici; i bottoni smaltati; la tavolozza satura per Stato |

## 4. Che cosa non è entrato

- Nessuna immagine di museo nei file del gioco.
- Nessun asset di altri giochi.
- Gli stemmi AI della fase 2.12.2 restano dichiarati come tali (`PHASE_2_15_HERALDRY_FLAGS.md`).
