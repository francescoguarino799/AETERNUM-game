# ElectoralSim in AETERNUM: analisi e decisione

## Che cos'è ElectoralSim

- **Repository**: https://github.com/Ayush12358/ElectoralSim.
- **Versione analizzata**: 0.2.1, commit `bb2db033` dell'8 giugno 2026.
- **Linguaggio**: Python 3.12 o superiore.
- **Dipendenze obbligatorie**: Mesa (agenti), Polars, NumPy, NetworkX, Numba,
  tqdm. Quelle facoltative sono Matplotlib, Plotly e Streamlit.
- **Dimensioni**: circa 21 700 righe di Python e 473 test pytest (`tests/`).
- **Licenza**: Apache License 2.0. `NOTICE` dice «ElectoralSim, Copyright 2025
  Ayush Maurya»; le intestazioni dei file dicono «Copyright 2025-2026 Ayush
  Joshi». Entrambi i nomi sono riportati nell'attribuzione.
- **Modello**: elettori-agenti di una democrazia contemporanea (preferenze,
  dinamiche d'opinione, collegi, dati elettorali indiani), sistemi di voto e un
  motore di governo:

  | File | Contenuto |
  |---|---|
  | `engine/coalition.py` | coalizioni |
  | `engine/government.py` | durata dei governi |
  | `engine/strain.py` | tensione tra i membri |
  | `engine/_hazards.py` | rischi |

L'ho letto file per file. Il codice non è stato eseguito: su questa macchina
Python non c'è.

## Che cosa serve ad AETERNUM e che cosa no

| Parte | Decisione | Perché |
|---|---|---|
| `systems/allocation.py`: D'Hondt, Sainte-Laguë, Hare, Droop | **portata** | ripartire i seggi di consigli, ceti e assemblee in base al peso delle fazioni |
| `engine/coalition.py`: coalizioni minime vincenti, minime connesse, stabilità prevista, formazione del governo, Laver-Shepsle | **portata** | governi di coalizione nelle repubbliche e nelle monarchie costituzionali; incarichi del gabinetto; coesione dell'opposizione |
| `engine/strain.py`: tensione della coalizione | **portata** | coesione e stabilità |
| `engine/government.py`: `collapse_probability`, modello sigmoide | **portata** | una coalizione perde un membro in base alla durata, alla tensione e alla stabilità |
| `engine/_hazards.py`: tipi di rischio (scandalo, crisi economica, defezione) | **adattata come idea** | i «rancori» delle fazioni sono scosse con probabilità legate a deficit, guerra, instabilità e capi ambiziosi; non è un porting del codice |
| `systems/alternative.py`: vincitore di Condorcet | **portata, con schede pesate** | elezione dei magistrati delle repubbliche dai consigli (gonfaloniere, rettore) |
| agenti elettori (Mesa), dinamiche d'opinione, collegi, metriche, dati indiani, GPU | **non usata** | presuppone elezioni di massa moderne: il 1444 non ha elettorati, partiti né sondaggi; sarebbe anacronistico e costoso |

## Strategia: porting selettivo in C++

- **Scartato un adapter verso Python.** Imporrebbe Python 3.12 e Numba a chi
  compila e gioca, violerebbe il vincolo «nessuna dipendenza Python obbligatoria
  senza necessità», sarebbe lento a ogni mese di 300 Stati e romperebbe il
  determinismo del checksum.
- **Scelto il porting.** Gli algoritmi utili sono funzioni pure e brevi, circa
  300 righe in C++ (`src/sim/electoral.hpp`, `src/sim/electoral.cpp`).
- **Interi nelle ripartizioni.** I voti sono confrontati moltiplicando in croce,
  senza virgola mobile, così ogni piattaforma dà gli stessi seggi.
- **Regola di parità.** Resta quella dell'originale: vince l'indice più basso,
  come `np.argmax`.
- **Soglie** in millesimi.
- **Schede di Condorcet** pesate per blocco, una per fazione con i suoi seggi,
  invece di una riga per elettore.
- **Ricerca esaustiva delle coalizioni** limitata a 16 partiti: le fazioni di
  uno Stato sono al massimo 6.

## Licenza e attribuzione

- `src/sim/electoral.cpp` porta l'intestazione Apache 2.0 dell'originale e la
  nota «Modified: ported from Python/NumPy to C++20».
- `src/sim/electoral.hpp` elenca i file d'origine e le modifiche.
- La licenza e l'avviso originali sono in `third_party/electoralsim/LICENSE` e
  `third_party/electoralsim/NOTICE`, citati in `THIRD_PARTY.md`.
- Apache 2.0 è compatibile con la licenza MIT di AETERNUM: il codice portato
  conserva la sua licenza, l'avviso va distribuito con il gioco e le modifiche
  sono dichiarate.

## Verifica

- **Test ripresi da ElectoralSim.** `tests/test_politics.cpp` (gruppo `Electoral`)
  riproduce i risultati attesi di `tests/test_engine.py`:
  - `[100, 80, 30]` con 5 seggi dà `[3, 2, 0]` con D'Hondt e `[2, 2, 1]` con
    Sainte-Laguë, Hare e Droop;
  - le soglie, compreso il quoziente Hare ricalcolato dopo la soglia;
  - l'invarianza della somma dei seggi;
  - Laver-Shepsle;
  - un caso di Condorcet con vincitore e uno ciclico.
- **Proprietà aggiunte.** Nelle coalizioni minime ogni membro è necessario; le
  coalizioni connesse rispettano la distanza; la tensione è nulla per membri
  coincidenti; la stabilità decresce con tensione e numero di partner; la
  probabilità di caduta vale 1 a fine mandato.

## Dove lavora nel gioco

| Funzione | Uso |
|---|---|
| `dhondt`, `sainte_lague` | seggi di Assemblea dei ceti, Consiglio maggiore, Dieta, Capitolo, Kurultai e parlamenti eletti |
| `hare_quota` | quote di potere delle fazioni, che sommano sempre a 1000 |
| `form_government`, `minimum_connected_winning`, `coalition_strain`, `predict_coalition_stability` | governo delle repubbliche, delle monarchie costituzionali e delle repubbliche rivoluzionarie |
| `minimum_connected_winning` sull'opposizione | un'opposizione senza coalizione connessa è «frammentata» e non fa rivoluzioni |
| `collapse_probability` | ogni mese una coalizione può perdere il membro meno convinto |
| `laver_shepsle` | ministeri del gabinetto alla fazione mediana su ciascuna dimensione |
| `condorcet_winner`, `plurality_winner` | elezione del capo della repubblica da parte del suo consiglio a ogni scadenza del mandato |
