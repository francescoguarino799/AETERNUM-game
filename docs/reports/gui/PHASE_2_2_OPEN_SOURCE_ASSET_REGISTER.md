# AETERNUM — Fase 2.2: Open Source Asset Discovery

**Stato:** shortlist preliminare verificata sulle pagine ufficiali; nessun asset è stato ancora importato nel repository.

## Shortlist

| Risorsa | Categoria | Licenza | Uso suggerito | Condizione |
|---|---|---|---|---|
| [Source Sans 3](https://github.com/adobe-fonts/source-sans) | Font UI | SIL Open Font License 1.1 | Testo, tabelle, HUD, controlli | Conservare file OFL e copyright; validare glifi e resa nel renderer |
| [IBM Plex](https://github.com/IBM/plex) | Font UI alternativo | SIL Open Font License 1.1 | Candidato A/B tipografico | Non includere nel bundle finale se non selezionato |
| IM FELL English (già nel progetto) | Font storico | OFL, come riportato nell'audit 2.1 | Titoli, nomi dinastici e intestazioni storiche | Verificare e conservare la copia della licenza effettivamente presente nel repository |
| [Lucide](https://github.com/lucide-icons/lucide) | Icone UI | ISC | Navigazione, azioni comuni, stato e impostazioni | Conservare avviso di copyright e licenza nel pacchetto |
| [Game-icons.net](https://game-icons.net/about.html) | Icone tematiche | CC BY 3.0; alcuni file CC0 | Guerra, eserciti, diplomazia, commercio | Attribuire l'autore per ogni icona; controllare licenza del singolo file |
| [Kenney](https://kenney.nl/support) | Asset 2D/3D generici | CC0 per gli asset delle relative pagine | Prototipi e materiale generico | Conservare il file di licenza incluso nel pacchetto scaricato |
| [Poly Haven](https://polyhaven.com/license) | Texture, modelli 3D, HDRI | CC0 | Materiali e oggetti ambientali | Verificare il record dell'asset scaricato e conservarne la provenienza |
| [Natural Earth](https://www.naturalearthdata.com/about/terms-of-use/) | Dati geografici | Public Domain | Base geospaziale già usata | Mantenere nota di provenienza consigliata |
| [RmlUi](https://github.com/mikke89/RmlUi) | Framework UI C++ | MIT | Candidato al confronto tecnico | Non è adottato finché il prototipo comparativo non è concluso |

## Non approvati automaticamente

OpenGameArt, Sketchfab, Wikimedia Commons, repository di modelli medievali e archivi museali possono contenere risorse utili, ma ogni file ha una licenza e condizioni proprie. Non scaricare interi pacchetti senza controllare la licenza dei singoli asset e l'eventuale presenza di contenuti con restrizioni non compatibili con la distribuzione del gioco.

## Struttura consigliata nel repository

```text
docs/
  assets/
    ASSET_REGISTER.md
    ATTRIBUTIONS.md
licenses/
  fonts/
  icons/
  models/
assets/
  fonts/
  icons/
  textures/
  models/
```

La struttura effettiva va adattata a quella già esistente: non creare copie se il progetto possiede già un registro centralizzato delle licenze.

## Schema obbligatorio per ogni asset importato

```yaml
asset_id: lucide-swords
file_path: assets/ui/icons/swords.svg
asset_name: Swords
creator: Lucide contributors
source_url: https://github.com/lucide-icons/lucide
license: ISC
license_version: current-at-import
attribution_required: true
attribution_text: "Copyright Lucide Icons and Contributors; ISC License"
modifications: "Color and stroke adjusted to AETERNUM UI token system"
verified_on: YYYY-MM-DD
source_revision: "<tag, release o commit>"
```

## Regole di approvazione

1. La pagina ufficiale e la licenza inclusa nel download devono essere coerenti.
2. La licenza si registra per singolo asset, non per sito o marketplace.
3. Non rimuovere copyright, crediti o avvisi richiesti.
4. Preferire CC0, Public Domain, MIT, ISC e OFL per ridurre gli obblighi di distribuzione; CC BY è ammessa con attribuzione completa.
5. Non introdurre asset con licenza non chiara, non commerciale o incompatibile con la distribuzione prevista.
6. Per ogni pacchetto scaricato conservare una copia della licenza originale e la versione esatta.
7. Prima del rilascio, eseguire una revisione delle licenze di tutte le risorse e delle dipendenze transitive.

**Nota:** questa lista è una shortlist tecnica, non un parere legale. Le condizioni vanno ricontrollate al momento dell'importazione e della distribuzione.
