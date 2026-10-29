# Eventi di corte in Lua

`src/sim/court_events.{hpp,cpp}`. Script: `data/scripts/court.lua`.
Dipendenze:
- Lua 5.4.9 (MIT): scaricata da CMake in `.deps/` con l'hash SHA-256 verificato;
- sol2 3.3.0 (MIT): in `third_party/sol2`, con una correzione documentata in
  `PATCH.md`.

Verificati con Clang 23, C++20 e gli avvisi del progetto come errori. GCC e
MSVC non sono stati provati, come per il resto del progetto.

## Perché Lua, e fin dove

Lua scrive eventi di corte estendibili senza ricompilare. La logica critica
resta in C++:
- validazione delle azioni;
- guerre, trattati, successioni;
- salvataggio e integrità dello stato.

Lo script non vede le strutture del gioco: riceve una copia di pochi valori e
può solo chiedere effetti limitati.

## Forma di uno script

```lua
events = {
  { id = "giuramento_erede", once = true,
    condition = function(ctx) return ctx.heir ~= nil and ctx.heir.age >= 16 end,
    effect = function(ctx) ctx:add_stability(0.25); ctx:log("l'erede giura") end },
}
```

- `id`: obbligatorio e unico.
- `once = true`: una volta per Stato.
- `cooldown_years = N`: al massimo una volta in N anni. Le chiavi sono in
  `GameState::fired_keys`, quindi nel salvataggio: niente ripetizioni dopo un
  caricamento.
- Ogni mese, dopo la diplomazia (sistema `court_events`), ogni evento viene
  provato su ogni Stato con territorio.

### Il contesto `ctx` (solo lettura)

| Campo | Valore |
|---|---|
| `tag`, `name` | lo Stato |
| `year`, `month` | la data |
| `player` | vero per lo Stato del giocatore |
| `stability`, `treasury` | punti, ducati |
| `at_war` | in guerra con qualcuno |
| `allies` | sigle degli alleati |
| `ruler` | `{name, age, historical}` |
| `heir` | `{name, age, relation}` o `nil` |

Metodi, con i due punti: `ctx:has_trait(id)`, `ctx:opinion_of(sigla)`,
`ctx:chance(per_mille)`. Il caso viene dal flusso della campagna, quindi la
partita resta riproducibile.

### Effetti (gli unici possibili)

| Metodo | Limite |
|---|---|
| `ctx:add_stability(punti)` | ±0,5 per chiamata |
| `ctx:change_opinion(sigla, punti)` | che cosa quello Stato pensa di questo, ±20 |
| `ctx:log(testo)` | una riga nel registro (al massimo 240 caratteri) |

Gli effetti vengono raccolti e **applicati solo se l'effetto termina senza
errori**. Un errore a metà non lascia nulla di applicato (test
`ScriptRunsWithBoundedEffectsAndNoPartialChanges`).

## Sicurezza ed errori

- **Sandbox**: niente `io` né `os`; tolti `load`, `loadfile`, `dofile`,
  `require`, `collectgarbage`, `print`, `rawset`, `rawget`, `setmetatable`,
  `getmetatable`, `math.random` e `math.randomseed`.
- **Limite**: 200 000 istruzioni per chiamata; un ciclo infinito diventa un
  errore e il gioco continua.
- **Contesto**: è in sola lettura. I suoi metodi valgono solo durante la sua
  chiamata: un contesto conservato dallo script e riusato dopo dà errore,
  invece di toccare dati che non esistono più.
- **Script non valido** al caricamento (sintassi, manca `events`, id ripetuti o
  mancanti): non viene caricato, la console dice perché, il gioco va avanti
  senza eventi di corte.
- **Errore durante una partita**: una riga «errore nello script degli eventi di
  corte» nel registro, una volta per evento.

## Prestazioni

Le funzioni dell'API sono create una volta al caricamento; per ogni Stato si
costruisce solo una tabella di valori. Con la prima versione, che creava le
funzioni per ogni Stato, gli eventi costavano circa 0,49 ms per giorno simulato;
ora circa 0,18, con lo stesso checksum.

Misura dell'intera simulazione con `aeternum_sim run --until 1449-01-01` (5 anni,
tutte le IA, build ci), 27 ottobre 2026: da 2,0 a 2,2 ms per giorno simulato a
seconda dell'esecuzione. Prima di corti, dinastie ed eventi era 1,44.

## Gli eventi del gioco

| Evento | Quando | Effetto |
|---|---|---|
| `giuramento_erede` | una volta, quando l'erede compie 16 anni | stabilità +0,25 |
| `ambasceria_cortese` | sovrano diplomatico, in pace, con alleati, 25 % ogni 5 anni | opinione degli alleati +10 |
| `consiglio_di_guerra` | sovrano aggressivo in guerra, stabilità sotto 1, 30 % ogni 4 anni | stabilità +0,2 |
| `sovrano_anziano` | una volta, sovrano di almeno 66 anni con un erede | stabilità −0,2 |

In 5 anni senza giocatore gli eventi sono scattati 207 volte.
