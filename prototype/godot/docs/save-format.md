# Formato dei salvataggi

Implementazione: `src/persistence/save_game.gd`. Test: `tests/unit/test_save_game.gd`.

- Percorso del salvataggio rapido: `user://saves/partita_rapida.json`
  (su Windows: `%APPDATA%\Godot\app_userdata\AETERNUM\saves\`).
- Scrittura atomica: si scrive `*.json.tmp` e poi lo si rinomina, così un crash
  non lascia mai un salvataggio a metà.

## Contenuto (versione 1)

```json
{
  "format": "aeternum-save",
  "version": 1,
  "game_version": "0.1.0",
  "scenario_id": "demo_1444",
  "date": "1444-03-16",
  "player_tag": "VEN",
  "nations": {
    "VEN": { "treasury_millis": 123450, "last_month_income_millis": 4100, "last_month_expenses_millis": 750 }
  },
  "provinces": {
    "venezia": { "owner": "VEN", "base_tax": 7, "base_production": 10, "base_manpower": 2 }
  }
}
```

Si salva solo lo **stato mutabile**. Nomi, colori, forme e adiacenze vengono
ricaricati dallo scenario indicato da `scenario_id`.

## Caricamento e validazione

Un salvataggio viene rifiutato, con un messaggio leggibile, se:

- non è JSON valido o `format` non è `aeternum-save`;
- `version` è più recente di quella supportata dalla build;
- lo scenario non esiste più o contiene errori;
- cita una nazione o una provincia sconosciuta, o un proprietario inesistente;
- la data non è valida o cade fuori dalla campagna;
- un valore ha il tipo sbagliato.

Le province assenti dal file mantengono i valori iniziali dello scenario.

## Evoluzione

Ogni modifica incompatibile incrementa `SaveGame.VERSION` e aggiunge una
migrazione in `SaveGame._migrate()`, con un test che carica un salvataggio della
versione precedente.
