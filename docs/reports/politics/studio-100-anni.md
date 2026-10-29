# Politica interna: studio di 100 anni senza giocatore

`aeternum_sim run --root . --seed S --days 36500`, campagna `world_1444`, tre semi
(1444, 7, 99), il 28 ottobre 2026. Sono attivi:
- economia e IA economica;
- eserciti e IA militare;
- dinastie, diplomazia e IA diplomatica;
- eventi di corte;
- politica interna.

Si confrontano due versioni:
- **prima**: la politica della fase precedente;
- **dopo**: la versione consolidata di questa fase, cioè:
  - gruppi sociali;
  - reazione diplomatica alle crisi interne;
  - potatura dei morti da 40 anni;
  - cambio di dinastia al posto delle trasformazioni a vuoto;
  - famiglie che emergono fino al numero previsto dal regime.

All'inizio: 300 Stati, 7323 persone politiche, 3538 famiglie.

## Risultati

| Misura (per seme: 1444 / 7 / 99) | Prima | Dopo |
|---|---|---|
| Persone politiche registrate dopo 100 anni | 24 587 / 24 748 / 24 512 | 20 493 / 20 393 / 20 341 |
| Famiglie vive dopo 100 anni | non misurato | 3567 / 3551 / 3553 |
| Famiglie estinte / emerse | non misurato (il conteggio leggeva il diario) | 2601 / 2630 · 2643 / 2656 · 2676 / 2691 |
| Crisi di governo aperte | 2670 / 2739 / 2858 | 1914 / 2037 / 2128 |
| Crisi di controllo | 18 / 25 / 18 | 11 / 19 / 21 |
| Crisi rivoluzionarie | 3 / 1 / 3 | 2 / 0 / 2 |
| Sollevazioni | 16 / 22 / 17 | 12 / 15 / 17 |
| Esiti | trasformazioni 4 / 17 / 12, vittorie 7 / 5 / 5, cambi di governo 5 / 0 / 0 | cambi di governo 4 / 11 / 12, vittorie 7 / 4 / 5, repressione 1 / 0 / 0 |
| Cambi di regime | 11 / 22 / 17 | 7 / 4 / 5 |
| Stati in crisi alla fine | 19 / 17 / 17 | 16 / 19 / 16 |
| Repubbliche oligarchiche alla fine (17 all'inizio) | 10 / 12 / 12 | 10 / 13 / 12 |
| Guerre dichiarate | 144 / 147 / 153 | 134 / 137 / 148 |
| Costo della simulazione, ms per giorno | 4,1 / 5,4 / 4,0 | 3,6 / 4,2 / 4,3 |

## Che cosa dicono

- **Crisi di governo.** Circa 6–7 per Stato in un secolo, una ogni 15 anni; a
  ogni momento ne è in crisi circa il 6%. Né congelamento né crisi permanente.
- **Crisi gravi.** Restano rare: 10–20 di controllo e al massimo 2
  rivoluzionarie in un secolo su 300 Stati.
- **Cambi di regime.** Sono reali. Prima, le «trasformazioni» erano spesso
  riforme dalla repubblica oligarchica alla stessa repubblica, o un sultanato
  rovesciato in un sultanato: ricostruzioni senza effetto. Ora quelle sollevazioni
  diventano cambi di governo o cambi di dinastia.
- **Repubbliche.** Da 17 a 10–13 in un secolo, diventate signorie. Il segno è
  plausibile: l'Italia del Quattrocento e del Cinquecento lo conobbe. L'entità
  va però valutata giocando.
- **Persone.** Senza potatura, 24 500 dopo 100 anni e in crescita. Con la
  potatura e le famiglie che si rinnovano, 20 400. Le famiglie vive restano
  quelle dell'inizio, circa 3550: le casate si estinguono e ne sorgono di nuove,
  ma il numero non si svuota.
- **Diplomazia.** Uno Stato in crisi grave non apre guerre e i vicini lo vedono
  più debole. Le guerre dichiarate calano di poco (tra −3 e −7%).
- **Costo.** Resta tra 3,6 e 4,3 ms per giorno; per confronto, 2,7 senza
  politica, misurati su 20 anni. Le misure di durata dipendono dal carico della
  macchina: la variazione tra un seme e l'altro dello stesso codice arriva al 30%.

## Che cosa non dicono

- Se la politica è divertente o leggibile: non è mai stata giocata né vista a
  schermo.
- Se le proporzioni sono storiche: pesi e soglie sono scelte di progetto.
- Come va su 377 anni: lo studio arriva a 100.
