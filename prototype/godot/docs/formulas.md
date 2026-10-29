# Formule e regole

Ogni formula qui descritta è implementata nel codice indicato e coperta da test.
I parametri si modificano in `data/rules/`, non nel codice.

## Tempo

- L'unità della simulazione è il **giorno**. Il tempo parte in pausa.
- Velocità 1–5 = 1, 3, 8, 20, 50 giorni per secondo reale
  (`TimeController.DAYS_PER_SECOND`).
- Un singolo frame non può produrre più di 10 giorni: un blocco della finestra
  non provoca una raffica di giorni; il tempo arretrato viene scartato.
- La campagna termina alla data `end_date` di `data/rules/campaign.json`
  (31 dicembre 1821). Raggiunta quella data il tempo non avanza più.

Test: `tests/unit/test_time_controller.gd`, `tests/unit/test_simulation.gd`.

## Calendario

Calendario gregoriano prolettico: un anno è bisestile se divisibile per 4,
tranne i secoli non divisibili per 400 (1500 e 1700 no, 1600 sì). Il 1444 è
bisestile (366 giorni).

Test: `tests/unit/test_game_date.gd` verifica, tra l'altro, ogni giorno dal
1° gennaio 1444 al 31 dicembre 1821.

## Valuta

Tutti gli importi memorizzati sono interi in **millesimi di ducato**
(1 ducato = 1000). Nei calcoli mensili si usano decimali, arrotondati una sola
volta (al millesimo, metà lontano da zero) quando il risultato viene applicato.

## Bilancio mensile (`src/core/economy.gd`)

Parametri (`data/rules/economy.json`):

| Chiave | Valore | Significato |
|---|---|---|
| `tax_income_per_base_tax_yearly` | 1,0 | ducati all'anno per punto di tasse |
| `production_income_per_base_production_yearly` | 0,5 | ducati all'anno per punto di produzione |
| `court_upkeep_monthly` | 0,5 | costo fisso mensile della corte |
| `administration_upkeep_per_province_monthly` | 0,05 | costo mensile per provincia posseduta |

Per ogni provincia *p*:

```
tasse(p)      = base_tax(p)        × tax_income_per_base_tax_yearly / 12
produzione(p) = base_production(p) × production_income_per_base_production_yearly / 12
```

Per ogni nazione *N* con le province *P(N)*:

```
entrate(N) = Σ tasse(p) + Σ produzione(p)                   per p in P(N)
uscite(N)  = court_upkeep_monthly
           + administration_upkeep_per_province_monthly × |P(N)|
saldo(N)   = entrate(N) − uscite(N)
```

- Il saldo viene applicato al tesoro il **primo giorno di ogni mese**, per il
  mese appena concluso, a tutte le nazioni.
- `entrate` e `uscite` sono arrotondate separatamente al millesimo.
- Una nazione senza province non ha né entrate né uscite.
- Il tesoro può diventare negativo. **Il debito non ha ancora conseguenze**
  (prestiti, bancarotta e instabilità sono previsti in milestone successive).
- La manodopera (`base_manpower`) non ha ancora usi.

Esempio — Firenze (tasse 7, produzione 9):
`7 × 1,0 / 12 + 9 × 0,5 / 12 = 0,583 + 0,375 = 0,958` ducati al mese.

Il tooltip del saldo nella barra superiore mostra la stessa scomposizione.

Test: `tests/unit/test_economy.gd`.
