# Componenti di terze parti

Registro dei progetti esterni usati o studiati da AETERNUM. Va **esteso**, mai
riscritto: ogni fase aggiunge le sue righe con la data.

Regola: codice MIT/BSD/zlib si può riusare solo dopo aver letto la licenza e
conservando l'avviso di copyright; codice GPL/LGPL **non** entra nel progetto
(solo studio del comportamento, riscrittura indipendente).

## Codice esterno incluso nel progetto

Le dipendenze di build (SDL3, librerie scaricate da CMake e simili) sono
dichiarate nei file CMake del progetto e non sono ripetute qui.

Nessun codice copiato o adattato da progetti esterni elencati sotto.

## Progetti studiati

| Data | Progetto | Licenza (verificata) | Commit letto | Uso | Note |
|---|---|---|---|---|---|
| 2026-12-14 (4.7) | [OpenGS](https://github.com/Thomas-Holtvedt/opengs) | MIT, © 2025 Thomas-Holtvedt | 8cf999c | Algoritmo reimplementato (impulso della selezione) e riferimento architetturale | Nessun file copiato. Shader JFA/SDF non adottati: richiedono compute shader (GLSL 450), assenti in GL 3.3 |
| 2026-12-14 (4.7) | [OpenVic](https://github.com/OpenVicProject/OpenVic) | MIT, © 2023 OpenVicProject; logo CC-BY-SA-4.0 | 76cde68 | Riferimento architetturale (separazione simulazione / presentazione, date di partenza nella lobby) | Nessun file copiato; il logo non è usato |
| 2026-12-14 (4.7) | [gs-map-editor](https://github.com/OneBogdan01/gs-map-editor) | MIT, © 2025 Bogdan Mocanu | 77fbbdd | Non usato | Lo shader HQX dichiara di venire da OpenGS: provenienza da chiarire. Le immagini di esempio potrebbero derivare da un gioco commerciale: non usarle |
| 2026-12-14 (4.7) | [Age-Of-History-Of-Conquest](https://github.com/exgg1453/Age-Of-History-Of-Conquest) | **GPL-3.0** | 1281c98 | Solo studio del comportamento | Nessun codice, nessuna struttura copiata. Idee riscritte da zero: ordinamento per territorio, numero di province nell'elenco |

Dettagli: [reports/PHASE_4_7_OPEN_SOURCE_REVIEW.md](reports/PHASE_4_7_OPEN_SOURCE_REVIEW.md).
