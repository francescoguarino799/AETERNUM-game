# Fase 2.11 — copertura dei caratteri (vietnamita)

## 1. Che cosa mancava, e dove

Nella 2.10 «Đại Việt» si leggeva «Đ?i Vi?t» nel pannello e «Đai Viet» sulla mappa. La tabella `cmap` dei file
distribuiti (`node tools/ui_design/cmap_vietnamese.js assets/fonts/*.ttf`, risultato in
`artifacts/phase-2.11/fonts/cmap_vietnamese.txt`):

| File | Punti di codice | Lettere vietnamite precomposte mancanti (su 134) | Segni combinanti mancanti |
|---|---:|---:|---|
| `SourceSans3-Regular.ttf` (Adobe, release 3.052R) | 1.614 | **0** | nessuno |
| `SourceSans3-Semibold.ttf` | 1.614 | **0** | nessuno |
| `IMFeENrm28P.ttf` (IM FELL English) | 352 | 96 | U+0300 U+0301 U+0303 U+0309 U+0323 |
| `IMFeENsc28P.ttf` (IM FELL English SC) | 340 | 96 | gli stessi |

Le 134 lettere sono Ă ă Â â Đ đ Ê ê Ô ô Ơ ơ Ư ư e tutte le vocali con i cinque toni (grave, acuto, gancio, tilde, punto
sotto), maiuscole e minuscole.

**Source Sans 3 non era incompleto**: la release distribuita è quella completa. Il limite era dell'atlante del motore
(`render::FontAtlas`), che impacchettava solo Latin-1, Latin Extended-A (fino a U+017F) e la punteggiatura: tutto il
resto diventava il carattere sostitutivo (interfaccia) o la lettera ASCII più vicina (nomi della mappa). Il motore non
componeva una lettera seguita da un segno combinante.

## 2. Soluzione

Nessun font nuovo, nessuna sostituzione delle famiglie.

1. **Intervalli dell'atlante**: Latin Extended-B (U+0180–U+024F, Ơ ơ Ư ư), segni combinanti (U+0300–U+036F), Latin
   Extended Additional (U+1E00–U+1EFF, le vocali con i toni). Si impacchettano solo i caratteri che il font ha (prima
   anche i mancanti, come riquadri vuoti): l'atlante cresce poco.
2. **Composizione**: una lettera seguita da segni combinanti è disegnata come la lettera precomposta, quando Unicode ne
   ha una («e» + punto sotto + circonflesso, in un ordine o nell'altro, è «ệ»). Le tabelle (`src/render/latin_tables.inc`)
   sono generate da `tools/ui_design/latin_tables.js` con i dati Unicode di Node (Unicode 17.0), non scritte a mano; un
   segno senza lettera precomposta resta com'è.
3. **Ripiego per IM FELL**: le lettere che IM FELL non ha vengono da **Source Sans 3 Regular** (già nel gioco, stessa
   licenza OFL), solo quelle:
   - minuscole, segni e simboli all'altezza della x di IM FELL, maiuscole all'altezza delle sue maiuscole (misurate sui
     contorni di «x» e «H» dei due font), sulla stessa linea di base;
   - nel maiuscoletto (IM FELL English SC, i nomi della mappa) una minuscola mancante è la **maiuscola** di Source Sans
     all'altezza del maiuscoletto di IM FELL, come fa il font per le sue lettere;
   - nessuna crenatura fra due font diversi;
   - IM FELL resta il font di titoli e nomi; Source Sans 3 il font primario dell'interfaccia (che non ha bisogno del
     ripiego).

Dove: `FontOptions::fallback` e `small_caps` (`src/render/font.hpp`); facce `Historic` e `HistoricCaps` dei componenti
(`src/ui/fonts.cpp`); nomi della mappa e titoli nativi (`Application::load_fonts`, `src/app/atlas_ui.cpp`).

## 3. Test

`tests/test_ui_components.cpp`:

| Test | Che cosa |
|---|---|
| `UiTextVietnamese.SourceSansDrawsEveryLetterAndToneWithoutReplacement` | le 134 lettere presenti nell'atlante; testi reali («Đại Việt», «ĐẠI VIỆT», «Bình Ngô đại cáo», «Nguyễn Trãi» e l'apertura del Bình Ngô đại cáo di Nguyễn Trãi, 1428) con un glifo per lettera; nessun carattere sostitutivo; nessun ripiego |
| `UiTextVietnamese.CombiningMarksAreDrawnAsThePrecomposedLetter` | «Việt» scritto con i segni combinanti, nei due ordini, misura e usa gli stessi glifi della forma precomposta; «città» con l'accento combinante diventa «città»; un segno senza lettera precomposta resta |
| `UiTextVietnamese.ImFellTakesOnlyTheLettersItLacksFromTheFallbackOnItsBaseline` | le 134 lettere presenti; «a» e «Đ» di IM FELL, «ạ» dal ripiego; nessuna lettera ripiegata in ASCII; italiano e inglese («Città, perché è là…», «Kingdom of England — 1444», «Ducato di Württemberg») misurano esattamente come senza ripiego; «ơ» sulla linea di base di «o» e di larghezza simile |
| `UiTextVietnamese.SmallCapsDrawMissingLowercaseAsSmallCapitals` | nel maiuscoletto «ơ» è la maiuscola di Source Sans, più bassa di «Ơ», sulla stessa linea di base; «Đại Việt» con 8 glifi |
| `UiText.EllipsizeInOnePass…` (2.10) | invariato: l'accorciamento compone le lettere come la misura |

## 4. Limiti

- Il ripiego mescola due disegni: nei titoli in IM FELL le vocali vietnamite con i toni hanno il disegno di Source Sans
  (a parità di altezza). È la scelta richiesta (nessun font nuovo per pochi titoli); un serif con il vietnamita (per
  esempio Noto Serif) sarebbe più vicino a IM FELL, ma è un font in più da distribuire.
- Nessuno shaping: un segno combinante senza lettera precomposta è disegnato dopo la lettera, non sopra.
- Nomi in altre scritture (cinese, arabo, devanagari) restano fuori dall'atlante.
