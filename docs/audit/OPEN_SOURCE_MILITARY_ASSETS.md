# AETERNUM — Risorse open source per battaglie e assedi (31 ottobre 2026)

Catalogo richiesto dalla fase «Sistema di battaglie e assedi»: che cosa esiste, con quale licenza, che cosa serve per usarlo in AETERNUM e che cosa è stato davvero integrato.

**In breve.** Nessun asset di terzi è stato integrato in questa fase.
- La grafica nuova (città fortificata intatta e con la breccia, padiglione, trabucco, torre d'assedio) è geometria procedurale del progetto, come le miniature esistenti (`docs/miniatures.md`), sotto la licenza del codice (MIT).
- La pipeline accetta già un modello glTF di terzi per ogni categoria, con autore, fonte e licenza obbligatori nel manifesto (`assets/armies/models/manifest.json`).
- Il candidato migliore per le macchine d'assedio e le mura è il *Castle Kit* di Kenney (CC0). Non è stato scaricato: il sito rifiuta gli scaricamenti automatici (403) e il contenuto esatto dell'archivio non è verificabile da qui (§3).

Convenzioni:
- **verificato**: letto alla fonte ufficiale (file di licenza, API di GitHub, pagina del pacchetto);
- **secondario**: riportato da una copia o da un motore di ricerca, non letto alla fonte;
- **non verificato**: non trovato.

## 1. Fonti valutate

### 1.1 0 A.D. (Wildfire Games)
- **Repository:** il mirror `github.com/0ad/0ad` è archiviato: la descrizione dice «migrated to https://gitea.wildfiregames.com on August 20th 2024» (verificato, API di GitHub).
- **Licenze** (verificato, `LICENSE.txt` alla radice e `binaries/data/mods/public/art/LICENSE.txt`):
  - codice e dati del gioco: GPL 2 o successiva;
  - `mods/*/art` e `mods/*/audio`: **CC BY-SA 3.0**. L'attribuzione deve citare «Wildfire Games», con un collegamento alla licenza e a wildfiregames.com. Chi distribuisce questi file, anche modificati, deve distribuirli sotto CC BY-SA. Alcune texture derivano da CGTextures, con un permesso speciale per la CC BY-SA.
- **Formati** (verificato, elenco delle cartelle):
  - modelli COLLADA `.dae` (`art/meshes/skeletal`, `structural`, `props`);
  - animazioni `.dae` in `art/animation/{biped,mechanical,quadraped,…}`;
  - composizione degli attori in XML;
  - texture DDS/PNG.
- **Ambientazione** (verificato, `simulation/data/civs`): ateniesi, britanni, cartaginesi, galli, Han, iberi, kushiti, macedoni, Maurya, persiani, tolemaici, romani, seleucidi, spartani. È antichità classica: niente uomini d'arme, nessuna balestra del Quattrocento, nessun trabucco a contrappeso europeo.
- **Giudizio: non integrato.**
  1. Anacronistico per il 1444.
  2. La CC BY-SA obbliga a distribuire sotto la stessa licenza gli asset derivati, mentre il resto della grafica del progetto è MIT, CC0 o CC BY: si potrebbe fare solo tenendoli separati e dichiarati.
  3. Il COLLADA e gli scheletri richiedono Assimp (o una conversione esterna) e un sistema di animazione scheletrica che il motore non ha (§4).

  Resta un riferimento utile per le animazioni delle macchine (`art/animation/mechanical`).

### 1.2 Kenney (kenney.nl)
- **Castle Kit:**
  - licenza «CC0 1.0 Universal», uso commerciale permesso (verificato, pagina itch.io ufficiale `kenney-assets.itch.io/castle-kit`);
  - formati OBJ, FBX, glTF, «Over 70 models», «plus siege weapons» (verificato, stessa pagina);
  - elenco dei modelli (secondario, una copia della pagina di presentazione trovata dal motore di ricerca): `siege-ballista`, `siege-catapult`, `siege-ram`, `siege-tower`, `siege-trebuchet`, ognuno anche nella variante `-demolished`;
  - mura, torri e porte: nome e argomento del pacchetto lo fanno pensare, ma non è verificato.
  - Lo scaricamento da kenney.nl risponde 403 agli strumenti automatici; il tentativo non è stato ripetuto con altri mezzi.
- **Retro Medieval Kit:** CC0, solo edifici e mura (già valutato, `ASSETS_LICENSES.md`).
- **Giudizio: candidato principale per le macchine d'assedio e le mura**, per tre ragioni:
  - licenza senza obblighi;
  - glTF già leggibile dal gioco (cgltf);
  - varianti «demolished» utili per la breccia.

  Lo stile è low-poly a colori piatti. Accanto ai soldati procedurali andrebbe provato su una schermata prima di adottarlo.

### 1.3 Quaternius (quaternius.com)
Tutte le informazioni sono verificate sulle pagine ufficiali.

| Pacchetto | Licenza | Formati | Contenuto |
|---|---|---|---|
| *Universal Animation Library* | CC0 | FBX, GLB, Blend (glTF e OBJ nel livello Standard) | «120+ Animations», rig umanoide universale per il retargeting |
| *Ultimate Fantasy RTS* | CC0 | FBX, OBJ, Blend, glTF | 128 modelli, «buildings in different evolution stages», non animati |
| *LowPoly Animated Knight* | CC0 | FBX, OBJ, Blend | animazioni idle, attack, death, walk, run e altre; già valutato e scartato nella fase delle miniature per lo stile |

- **Giudizio: non integrato.** Lo stile è quello «low-poly stilizzato» che la fase delle miniature ha scelto di evitare. Per le animazioni servirebbe la pelle scheletrica (§4).
- La *Universal Animation Library* è il riferimento giusto se il progetto adotterà figure animate.

### 1.4 Battle for Wesnoth
- **Licenza** (verificato, `README.md` del repository): «Most art and music is also licensed under the GNU GPL v2+, however new contributions are now licensed under the Creative Commons BY-SA v4.0». Quindi licenza per file, copyleft in entrambi i casi.
- **Formato:** sprite 2D per la mappa esagonale.
- **Giudizio: non integrato.** La licenza va accertata file per file e in ogni caso è copyleft; la grafica 2D non si accorda con le miniature 3D.
- Resta un riferimento per il ritmo delle animazioni d'attacco (affondo e ritorno in meno di mezzo secondo): `game::combat_pose` usa un ciclo dello stesso tipo, scritto da capo.

### 1.5 Già nel progetto
- *Toen's Medieval Strategy Sprite Pack* (CC BY 4.0, `assets/armies/ATTRIBUTION.md`): figure 2D di ripiego. Il foglio contiene anche una macchina d'assedio 16×16, già ritagliata nell'atlante e non usata.

## 2. Catalogo delle risorse

| Nome | Provenienza | Licenza | Formato | Categoria | Animazioni | Qualità | Compatibilità | Integrazione |
|---|---|---|---|---|---|---|---|---|
| fante (`infantry.glb`) | AETERNUM, `aeternum_models` | come il codice (MIT) | GLB | fanteria | pose rigide dal gioco (affondo, inclinazione, caduta) | 6.436 / 1.876 triangoli, materiali PBR, tessuto nel colore dello Stato | nativa | **integrato** (fase delle miniature) |
| uomo d'arme a cavallo (`cavalry.glb`) | AETERNUM | MIT | GLB | cavalleria | come sopra | 9.268 / 2.568 triangoli | nativa | **integrato** |
| alfiere (`standard_bearer.glb`) | AETERNUM | MIT | GLB | insegna dell'esercito | drappo che ondeggia | 5.850 / 1.652 triangoli | nativa | **integrato** |
| città fortificata (`fortress.glb`) | AETERNUM, questa fase | MIT | GLB | mura, torri, porta, mastio, castello | — | 1.470 / 472 triangoli; mura merlate, 4 torri con tetti conici, porta, mastio con bandiera dello Stato, case | nativa | **integrato** |
| città con la breccia (`fortress_breached.glb`) | AETERNUM, questa fase | MIT | GLB | mura danneggiate | — | 1.410 / 472 triangoli; tratto crollato, torre mozzata, macerie, fuliggine | nativa | **integrato** |
| padiglione (`tent.glb`) | AETERNUM, questa fase | MIT | GLB | accampamento | — | 948 / 316 triangoli; tetto nel colore dell'assediante | nativa | **integrato** |
| trabucco (`trebuchet.glb`) | AETERNUM, questa fase | MIT | GLB | macchina d'assedio | proiettile e polvere dal gioco | 1.164 / 452 triangoli; trabucco a contrappeso | nativa | **integrato** |
| torre d'assedio (`siege_tower.glb`) | AETERNUM, questa fase | MIT | GLB | macchina d'assedio | — | 456 / 296 triangoli | nativa | **integrato** |
| *Castle Kit* (trabucco, torre, ariete, catapulta, balista, varianti distrutte) | Kenney, kenney-assets.itch.io/castle-kit | CC0 1.0 (verificato) | OBJ, FBX, glTF (verificato) | macchine d'assedio, mura, torri | assenti (statici) | low-poly a colori piatti, modulare | glTF letto da cgltf; scala e orientamento dal manifesto | **proposto**: scaricare a mano l'archivio, una voce del manifesto per categoria |
| *Universal Animation Library* | Quaternius | CC0 (verificato) | GLB, FBX, Blend | animazioni umanoidi | 120+ | rig universale | richiede pelle scheletrica, non disponibile (§4) | **proposto** solo con un sistema di animazione |
| *Ultimate Fantasy RTS* | Quaternius | CC0 (verificato) | glTF, FBX, OBJ, Blend | edifici, unità | assenti | low-poly stilizzato | glTF compatibile | **non proposto**: stile |
| *LowPoly Animated Knight* | Quaternius | CC0 (verificato) | FBX, OBJ, Blend | cavaliere, comandante | sì (attack, death, walk, run, idle) | low-poly stilizzato | FBX da convertire; animazioni scheletriche | **non proposto**: stile, pelle scheletrica |
| unità e macchine d'assedio (lithobolos, oxybeles, ariete, torre) | 0 A.D., Wildfire Games | CC BY-SA 3.0 (verificato) | COLLADA `.dae`, DDS/PNG | fanteria, cavalleria, arcieri, macchine, fortificazioni | sì, scheletriche | buona, curata | anacronistica (antichità); servono Assimp e la pelle scheletrica | **non proposto** |
| sprite di unità | Battle for Wesnoth | GPL 2+ o CC BY-SA 4.0, per file (verificato in generale, non per file) | PNG | sprite 2D | sì, a fotogrammi | buona | 2D esagonale, non adatta alle miniature 3D | **non proposto**: copyleft, licenza per file |
| macchina d'assedio 16×16 | Toen, già nel progetto | CC BY 4.0 (verificato) | PNG | macchina d'assedio 2D | — | pixel art | ripiego 2D | presente, **non usata** |

**Categorie richieste che restano scoperte:**
- **Arcieri:** il gioco non ha un'unità di arcieri (`military.json` ha fanteria, cavalleria e artiglieria non reclutabile). Un modello senza l'unità mostrerebbe qualcosa che la simulazione non ha: non è stato fatto.
- **Comandante:** il comandante è un dato dell'esercito (nome, abilità), non una figura. Il pannello della battaglia ne mostra nome e abilità. Una figura distinta, per esempio un cavaliere con il pennacchio accanto all'alfiere, è una proposta.

## 3. Che cosa serve per adottare il *Castle Kit*
1. Scaricare `kenney_castle-kit.zip` dalla pagina ufficiale (circa 2 MB), in una cartella propria.
2. Aprire l'archivio e verificare la licenza inclusa (Kenney la distribuisce come `License.txt`) e i nomi dei file glTF.
3. Per ogni categoria (`trebuchet`, `siege_tower`, eventualmente `fortress`/`fortress_breached` con mura e torri composte), aggiungere una voce al manifesto. Il lettore la usa al posto del modello procedurale, senza codice nuovo:

   ```json
   {"category": "trebuchet", "file": "kenney/siege-trebuchet.glb", "height": 4.5, "yaw_degrees": 0,
    "author": "Kenney", "source": "https://kenney.nl/assets/castle-kit", "license": "CC0 1.0"}
   ```
4. Registrarla in `ASSETS_LICENSES.md`.
5. **Verifica visiva obbligatoria:** l'accostamento con le figure procedurali va giudicato su una schermata del gioco.

## 4. Librerie

| | Assimp | ozz-animation | Dear ImGui |
|---|---|---|---|
| Che cosa fa | importa circa 40 formati 3D (COLLADA, FBX, OBJ…) | animazione scheletrica: scheletri, campionamento, fusione, pelle | interfaccia immediata per strumenti |
| Licenza (verificata alla fonte) | BSD a 3 clausole (`LICENSE`, «assimp team») | MIT (`LICENSE.md`) | MIT (API di GitHub) |
| Ultima versione | v6.0.5 | 0.17.0 | v1.93.0 |
| Dimensioni del repository | circa 272 MB | circa 126 MB | circa 130 MB |
| Dipendenze | zlib (inclusa), molte facoltative | nessuna a runtime; gli strumenti `gltf2ozz` e `fbx2ozz` (quest'ultimo richiede l'SDK FBX di Autodesk) | nessuna (backend SDL3/OpenGL3 inclusi) |
| Compatibilità | C++17, compila con CMake | C++11 o successivo, OpenGL 3.3 va bene per la pelle in shader | C++11, backend SDL3 e OpenGL 3 ufficiali |
| Necessità oggi | **nessuna**: il gioco legge glTF con cgltf (MIT, già incluso); i formati di 0 A.D. e Quaternius si convertono in glTF una volta, fuori dal gioco (Blender) | **nessuna in questa fase**: alle dimensioni delle miniature sulla mappa (14–44 pixel per un uomo) un'animazione scheletrica non si distingue da una posa rigida animata | **nessuna**: il gioco ha un'interfaccia propria e un prototipo RmlUi; i pannelli di guerra usano quella |
| Costo d'integrazione | alto: tempo di compilazione e una dipendenza grande per un'importazione che si può fare offline | alto: formato delle mesh con pesi, shader di skinning, nuovo caricatore, conversione delle animazioni | medio: un secondo sistema d'interfaccia |
| Vantaggio rispetto a una soluzione interna | importazione di formati che il gioco non legge | animazioni vere dei personaggi, quando le figure saranno grandi (vista ravvicinata della battaglia) | strumenti di debug rapidi |
| Decisione | **non introdotta** | **non introdotta**; proposta per una fase con figure grandi | **non introdotta** |

**Soluzione adottata invece:** pose rigide per istanza (inclinazione, caduta, sollevamento) nello shader esistente delle miniature (`render/miniature_renderer.cpp`, attributo `i_pose`), più spostamenti lungo la direzione della figura calcolati da `game::combat_pose`. Si mantengono così:
- una sola chiamata istanziata per parte di mesh;
- nessuna dipendenza nuova;
- animazioni puramente visive.

## 5. Inventario degli asset aggiunti in questa fase

| File | Provenienza | Licenza | SHA-256 |
|---|---|---|---|
| vedi `assets/armies/models/manifest.json` (voci `fortress`, `fortress_breached`, `tent`, `trebuchet`, `siege_tower`) | generati da `aeternum_models` (`src/game/miniatures.cpp`) | come il codice di AETERNUM | rigenerabili e deterministici: `aeternum_models --out assets/armies/models` riscrive file identici byte per byte (verificato sui quattro modelli esistenti) |

Nessun file di licenza di terzi da conservare: nessun asset di terzi è stato aggiunto.
