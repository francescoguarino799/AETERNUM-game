# AETERNUM — Fase 2.2b: stato di avvio

**Verdetto attuale: AVVIATA, IMPLEMENTAZIONE BLOCCATA DALL'ASSENZA DEL SORGENTE NEL REMOTO.**

## Attività svolte in questo turno

- Confermata la decisione già approvata: UI nativa sopra `render::MapRenderer`.
- Creato il branch `phase-2.2b-ui-foundation` a partire da `phase-2.2-design-system`.
- Preparato il piano tecnico di integrazione, componenti, FontAtlas, MapRenderer, input, layout e criteri di accettazione.
- Nessuna modifica a `main`.
- Nessun file di codice simulato o dichiarato compilato.

## Stato del repository remoto

Il branch remoto collegato contiene i documenti della 2.2 e non espone le directory sorgente `src/`, `tests/`, `assets/`, `data/`, né il CMake del gioco. La richiesta di contenuto `src/` restituisce 404. Il report della 2.2 indica che i prototipi, i tool, i font e i token esistono invece nella copia di lavoro locale, ma non sono stati committati/pushati.

## Conseguenza

Non è corretto scrivere un'integrazione fittizia per `FontAtlas` e `MapRenderer` senza vedere le rispettive API e implementazioni reali. Non sono stati eseguiti build o test della 2.2b.

## Blocco da risolvere

Sincronizzare sul remoto o rendere disponibile un archivio aggiornato contenente almeno:
- `src/` completo, inclusi `render/`, `app/` e `game/`;
- `tests/`;
- `CMakeLists.txt` e configurazione CMake correlata;
- `assets/ui/theme/tokens.json`;
- `assets/localization/it.json` e `en.json`;
- `assets/fonts/SourceSans3-Regular.ttf`, `SourceSans3-Semibold.ttf` e licenza;
- `prototype/ui22/native/`;
- `tools/ui_design/`;
- configurazioni/istruzioni per build Release e script editor;
- `ASSETS_LICENSES.md` e `THIRD_PARTY.md`.

Il repository deve preservare eventuali modifiche locali: prima di sincronizzare, evitare reset o sovrascritture dei file già modificati. Il branch di questa fase è separato e pronto per ricevere l'integrazione.

## Prossimo intervento una volta disponibile il sorgente

1. Baseline pulita: stato Git, build e test.
2. Portare il nucleo nativo prototipale dentro il motore.
3. Correggere FontAtlas e MapRenderer.
4. Migrare Theme/UiContext e i componenti.
5. Integrare i ViewModel esistenti senza riscriverne le azioni.
6. Ripetere le prove d'input, aggiungendo U14.
7. Screenshot alle quattro risoluzioni, DPI 150% se disponibile.
8. CI/Release e rapporto finale.

**La 2.2b non è completata. La 2.3 non è iniziata.**
