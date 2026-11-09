# AETERNUM — Fase 2.2: Visual Identity & Design System

**Stato:** specifica progettuale preliminare. Non certifica prototipi compilati, test, screenshot o verifiche sul motore; tali prove richiedono il repository sorgente funzionante.

## Obiettivo

Definire token, tipografia, griglia, componenti, scala responsive, localizzazione, risorse open source e criteri di accettazione prima del redesign delle schermate. La mappa resta il centro. Direzione artistica: 60% leggibilità funzionale moderna, 25% estetica storica europea, 15% ornamento dinastico.

## Decisioni approvate

- La fondazione dei componenti diventa una 2.2b autonoma, successiva alla 2.2 e prima del redesign.
- Servizio messaggi minimo anticipato alla 2.5.
- Menu di pausa con Riprendi, Salva e Opzioni nella 2.3.
- Font e scala globale definiti nella 2.2.
- Localizzazione predisposta per italiano e inglese.
- Asset esterni ammessi se la licenza è verificata e registrata per singolo file.
- IM FELL English resta per titoli, nomi degli Stati e intestazioni storiche, non per testo minuto.

## 1. Sistema colore

### Palette approvata

| Token | HEX | Uso |
|---|---|---|
| `surface.primary` | `#18251F` | Sfondo HUD e pannelli principali |
| `surface.secondary` | `#26364A` | Navigazione, schede e superfici secondarie |
| `accent.gold` | `#A58A58` | Bordi, selezione, focus e decorazione |
| `surface.document` | `#D8C9A8` | Solo documenti: eventi, trattati, lettere, enciclopedia |
| `ink.document` | `#292725` | Testo su pergamena |

### Token funzionali proposti da validare

| Token | HEX | Uso |
|---|---|---|
| `text.primary` | `#F2EFE6` | Testo principale su superfici scure |
| `text.secondary` | `#C3C0B6` | Testo secondario e metadati |
| `text.disabled` | `#A4AAA4` | Testo disabilitato, con segnale non solo cromatico |
| `status.success` | `#8FC49A` | Positivo |
| `status.danger` | `#E58D83` | Errore/pericolo |
| `status.warning` | `#E0BD75` | Avviso |
| `status.info` | `#9CC2D3` | Informazione neutra |
| `button.gold.hover` | `#B99C66` | Hover primario |

Contrasto calcolato: testo primario su verde 13,8:1; su blu 10,69:1; testo secondario su blu 6,75:1; testo disabilitato su blu 5,19:1; inchiostro su pergamena 9,1:1; inchiostro su oro 4,52:1. Oro su blu 3,73:1: utilizzarlo come elemento grafico, non come testo normale. Ricalcolare sui colori renderizzati, alpha blending compreso.

Regole: pergamena mai come sfondo generale; le informazioni non devono dipendere solo dal colore; ogni nuovo colore deve avere un token; oro limitato a gerarchia, focus e dettagli.

## 2. Tipografia

**Candidato primario:** Source Sans 3, SIL Open Font License 1.1, adatto a interfacce utente. **Candidato di confronto:** IBM Plex Sans, OFL 1.1. La scelta va confermata con un prototipo comparativo in gioco. IM FELL English resta per titoli, nomi degli Stati, intestazioni e documenti editoriali. L'audit 2.1 indica che la licenza presente è OFL e che la copertura attuale arriva a U+017F: verificarne il file effettivo nel repository.

| Token | Dimensione logica | Uso |
|---|---:|---|
| `font.xs` | 12 | Metadati e legende |
| `font.sm` | 14 | Testo secondario |
| `font.md` | 16 | Corpo standard |
| `font.lg` | 20 | Titoli sezione e valori |
| `font.xl` | 24 | Titoli pannello |
| `font.2xl` | 32 | Titoli schermata/documento |
| `font.display` | 48 | Titolo principale |

Usare numeri tabulari per risorse, date e percentuali; line-height indicativa 1,35 per il corpo e 1,15 per titoli. Nessun testo funzionale sotto 12 unità logiche. Testare `à è é ì ò ù À È É €`, virgolette tipografiche, apostrofo, trattino lungo, ellissi, `%` e tutte le stringhe it/en. Evitare fallback silenzioso ad ASCII.

## 3. Griglia, spaziature e geometria

Scala base 4: `space.1=4`, `.2=8`, `.3=12`, `.4=16`, `.6=24`, `.8=32`, `.12=48`. Controlli standard 36–40 unità, compatti 28–32, prominenti 44–48. Icone 16/20/24/32; 24 ordinario. Bordi 1 unità, focus 2. Raggi 3 per controlli densi, 6 per pannelli, 10 per modali. Ornamentazione solo ai pannelli principali e ai documenti.

## 4. Scala globale e responsive

Separare pixel fisici e unità logiche. `effective_scale = display_content_scale × user_ui_scale`. Preferenze: 85, 90, 95, 100, 105, 110, 115, 120, 130, 140 e 150%; default 100%. Una sola trasformazione deve essere usata da layout, testo, hit-test e tooltip. Persistenza nella cartella preferenze SDL.

Finestra logica minima 1280×720. Sotto 1600 unità logiche, un solo pannello laterale alla volta. Sotto 1366, navigazione a sole icone e indicatori secondari raggruppati in “Altro”, senza eliminare dati in silenzio. Verifiche obbligatorie: 1280×720, 1600×900, 1920×1080, 2560×1440 e Windows DPI 150%.

## 5. Iconografia e asset

Lucide come base per icone funzionali (ISC). Game-icons.net per simboli tematici (CC BY 3.0: attribuzione del singolo autore). Kenney per asset CC0, Poly Haven per modelli/texture/HDRI CC0, Natural Earth per dati geografici Public Domain. Non assumere che tutti i file di un marketplace abbiano la stessa licenza: verificare ogni singolo asset e conservare l'avviso incluso nel download.

Il renderer attuale non dichiara un import SVG generalizzato: decidere nell'implementazione se convertire le icone in atlas/texture, evitando parsing runtime non necessario.

## 6. Contratto componenti UI

| Componente | Comportamento minimo |
|---|---|
| `Theme` | Token centralizzati, unica fonte dei valori |
| `Text` | UTF-8, wrap, ellissi, allineamento, numeri tabulari |
| `Button` | Primary/secondary/danger, hover, pressed, focus, disabled con motivo |
| `TabBar` | Attiva/inattiva/disabled e overflow “altre” |
| `ScrollArea` | Rotella, barra, tastiera, clipping |
| `List`/`Table` | Selezione, ordinamento, virtualizzazione |
| `Panel` | Header/body/footer, close/collapse, input bloccato dalla mappa |
| `Tooltip` | Ritardo, contenuto multilinea, posizionamento entro finestra |
| `Modal` | Focus, blocco input sottostante, pila livelli, Esc |
| `Confirm` | Conseguenze esplicite e annullamento per azioni irreversibili |
| `Toast` | Success/info/warning/error senza riutilizzare log non correlati |
| `MessageCenter` | Letto/non letto/pendente/scaduto, filtri e azioni persistenti |
| `Icon` | Nome semantico, dimensione e tono da mappatura centralizzata |
| `Frame` | Cornice sobria, eventuale nove-fette |
| `Chart` | Linea/barre, tooltip, leggibile senza codifica solo cromatica |
| `Slider`/`NumberInput` | Min/max/step/validation, solo per azioni supportate dal motore |

Conservare i view model esistenti `StateCard`, `CardTab`, `CardSection`, `CardRow`, `CardAction`, `HudLayout`, `strategic_indicators` e il percorso `game::run_card_action`. Non duplicare la logica di simulazione nei componenti visuali.

## 7. Nativo vs RmlUi

Raccomandazione preliminare: componenti nativi sopra `render::MapRenderer`, perché riusano pipeline e primitive esistenti e collegano direttamente i view model. La decisione finale resta un cancello obbligatorio: prototipo RmlUi e nativo devono usare gli stessi contenuti, casi input e dimensioni.

Prototipare tre viste: (1) HUD con data/pausa/velocità/indicatori; (2) Panel con TabBar, lista scrollabile e azioni; (3) Modal con focus, Invio, Esc e click. Misurare frame-time medio e p95, memoria, complessità dipendenze/build, correttezza hit-test e focus, localizzazione, testo lungo e costo di manutenzione. Registrare numeri, compromessi, codice del prototipo e decisione.

## 8. Localizzazione

Predisporre `assets/localization/it.json` e `en.json`. Tutte le stringhe UI devono avere chiavi stabili (`ui.menu.*`, `ui.hud.*`, `ui.diplomacy.*`, `ui.war.*`). Placeholder nominati e pluralizzazione prima dei testi dinamici; date/numeri/valute formattati separatamente. Nomi storici dai dati di campagna non vengono tradotti automaticamente. In 2.2 dimostrare il cambio lingua nel prototipo; migrare tutta l'app nelle fasi d'implementazione successive.

## 9. Registro licenze

Per ogni file esterno registrare percorso, nome/versione, autore, fonte originale, licenza e versione, attribuzione richiesta, modifiche, data di verifica e release/commit sorgente. Conservare copie delle licenze. Non introdurre asset con licenza incerta, non commerciale o non compatibile con la distribuzione.

## 10. Criteri di accettazione

- [ ] Mappate le 78 costanti colore disperse e definita la strategia token.
- [ ] Palette completa e contrasto verificato su stati/controlli reali.
- [ ] Confronto Source Sans 3 vs IBM Plex Sans; IM FELL limitato ai titoli.
- [ ] Scala a sette corpi e glifi Unicode verificati.
- [ ] Griglia, spaziature, componenti e regole responsive documentati.
- [ ] Scala unica provata alle quattro risoluzioni e DPI 150%.
- [ ] Prototipi nativo/RmlUi eseguiti sugli stessi tre casi, con misure.
- [ ] Decisione architetturale registrata.
- [ ] Almeno tre componenti prototipali funzionanti.
- [ ] Cambio lingua it/en dimostrato.
- [ ] Registro licenze creato; sfondo menu con licenza incerta escluso.
- [ ] Screenshot codice attuale archiviati; punti DV chiusi o esplicitamente aperti.
- [ ] Test UI 50/50 senza regressioni ed eventuali nuovi test elencati.

## Fuori ambito

La 2.2 non implementa menu pausa, salvataggio con nome, nuova HUD completa, centro messaggi completo, redesign delle 33 schermate o nuove meccaniche di simulazione. Questi interventi restano nelle fasi successive.

## Fonti ufficiali candidati

- RmlUi MIT: https://github.com/mikke89/RmlUi
- Source Sans 3: https://github.com/adobe-fonts/source-sans
- IBM Plex, OFL: https://github.com/IBM/plex
- Lucide, ISC: https://github.com/lucide-icons/lucide
- Game-icons.net, CC BY 3.0: https://game-icons.net/about.html
- Kenney, CC0: https://kenney.nl/support
- Poly Haven, CC0: https://polyhaven.com/license
- Natural Earth, Public Domain: https://www.naturalearthdata.com/about/terms-of-use/

**Esito:** specifica preparatoria; implementazione e verifiche sul motore non eseguite.
