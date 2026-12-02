# AETERNUM — E4.3: esposizione climatica degli eserciti (4 novembre 2026)

Una causa di perdite propria, separata da fame e battaglia. Preparazione invernale (E4.4) ed effetti sugli assedi (E4.5) non esistono. Nessuna battaglia e nessuna regola economica leggono questi dati.

**Convenzioni:** [M] misurato; [T] verificato da un test; [L] letto nel codice; [F] letto su una fonte; [P] provvisorio.

## 1. Dati CHELSA `hurs` e `sfcWind`: verifica su un mese [M]

Nessun download completo. **Questi dati non sono usati da E4.3.**

| Verifica | `hurs` | `sfcWind` |
|---|---|---|
| Periodo 1991-2020 | **340 file su 360: mancano da maggio 2019 a dicembre 2020** | **uguale** |
| Risoluzione 2′ | presente, livello 2 (10.800 × 5.220) | presente, uguale |
| Formato | GeoTIFF, 16 bit senza segno, DEFLATE, predittore 2 | uguale |
| Unità | %, scala 0,01 | m/s, scala 0,01 |
| Copertura | tutte le celle, fino a −89,87° | solo terra, 81,60° N - 56,53° S; niente Antartide |
| Valori grezzi, gennaio 2005 | 26,52 - 103,67 % | 0 - 35,46 m/s |
| Fino al livello 2, mese di prova | 45.750.542 byte | 22.893.939 byte |
| SHA-256 locale | `b1ca5948…` | `d63872eb…` |

- **Stessi file mancanti anche per `vpd` e `pet`;** `tas` e `clt` esistono per quei mesi. Il periodo comune è quindi più corto di quello di `tas`.
- **Il lettore GeoTIFF del progetto li legge per intero.** L'importatore invece li rifiuterebbe: `check_chelsa_file` vuole scala 0,1 e un intervallo di valori da temperatura. Servirebbe un'estensione.
- **Valori da controllare:** umidità oltre il 100 %, un vento medio mensile di 35 m/s in una cella, Mosca al 70 % e Manaus al 69 % di umidità in un gennaio, che paiono bassi. Non è una validazione.
- **Stima del download:** 340 × 45,7 MB + 340 × 22,9 MB ≈ 23 GB per 680 file. Con 1991-2018, 28 anni interi per ogni mese: 672 file, circa 23 GB. Da gennaio e luglio 2005.

## 2. Audit delle perdite [L]

| Causa | Dove | Quando |
|---|---|---|
| Battaglia | `take_losses`, da `fight` | giornaliera, in battaglia |
| Fame | `supply_and_attrition` | il 1° del mese, proporzionale a ciò che manca |
| Esposizione (nuova) | `expose` | giornaliera, mai il 1° del mese e mai in battaglia |

Il logoramento degli assedi riguarda le guarnigioni e non è toccato. Rinforzi e morale non cambiano.

## 3. Formule

```
severità freddo, dalla minima media L: 0 a −2 °C, 1 a −15, 2 a −25, 3 a −35 e oltre
severità caldo,  dalla massima media H: 0 a 32 °C, 1 a 38, 2 a 44 e oltre
in sosta in terre con linee di rifornimento: severità − 1 (mai sotto zero)

esposizione, severità S > 0:  E += guadagno × S × vulnerabilità × (1 − E/100)
             severità S = 0:  E −= recupero
             freddo: guadagno 4, recupero 3; caldo: guadagno 2,5, recupero 4
vulnerabilità, solo freddo:   (1 + 0,25 × fatica/100) × (1 + 0,5 × (1 − rifornimento))

perdita del giorno = tasso(S) × rampa(E)
tasso freddo: 0,1 % a S=1, 0,2 % a S=2, 0,4 % a S=3, lineare, da 0
tasso caldo:  0,015 % a S=1, 0,05 % a S=2
rampa: freddo da E=25 a 75; caldo da E=40 a 90
tetto: 20 % dell'esercito in un mese, somma di freddo e caldo
```

- **Accumulo frazionario:** ciò che è dovuto si tiene in uomini × milionesimi. Un esercito di 40 uomini perde come uno di 40.000 [T].
- **Marcia:** il freddo è quello del tratto, metà per provincia; il tratto del valico usa la fascia altimetrica della sua quota.
- **Temperature:** medie del mese interpolate fra le metà dei mesi, come in E4.1. Nessun giorno inventato.
- **Causa unica:** ogni uomo perso ha una sola causa [T]. `losses_by_cause` è un registro: salvato, non letto da alcuna regola, fuori dal checksum.

**Fatica e rifornimenti:** agiscono solo sulla velocità dell'esposizione, che ha un massimo. A esposizione piena non cambiano la perdita [T], quindi la stessa carenza non uccide due volte. Motivazione: [Young et al. 1998](https://pesquisa.bvsalud.org/portal/resource/pt/mdl-9760307) trovano che fatica, poco sonno e poco cibo riducono la difesa dal freddo; [uno studio del 2015](https://link.springer.com/10.1007/s00421-015-3184-y) non conferma l'effetto di due notti di restrizione. Sono soggetti moderni a 10 °C, non eserciti: il valore è una scelta provvisoria.

## 4. Parametri

25 valori: 18 provvisori, 7 di gioco, 0 storici o scientifici, 0 derivati. Un valore senza classe viene rifiutato [T]. **Nessuna fonte dà morti per grado.** Il tetto del 20 % è un limite di sicurezza.

La prima taratura dava 0,27 % per un inverno all'estero nella regione di Novgorod, troppo poco per contare in gioco; la seconda dà 2,95 %. È bilanciamento.

## 5. Malattie: non implementate

Servirebbero distribuzione geografica, condizioni favorevoli, periodo, durata e fonti. Non ci sono. Il clima da solo non basta ad assegnare malaria o tifo a una regione. Anche il caso più studiato è incerto: uno [studio preliminare sul DNA di 13 soldati di Vilnius](https://www.downtoearth.org.in/science-technology/why-did-napoleons-grand-armee-perish-in-the-1812-retreat-from-moscow-study-identifies-new-culprits) trova febbre paratifoide e ricorrente, non tifo, e propone una combinazione di fatica, freddo e malattie. **Progetto per il futuro:** una quarta colonna nel registro, una causa per malattia con la propria distribuzione e fonte, nessuna deduzione automatica dal clima.

## 6. Scenari [M]

Solo freddo e caldo, senza fame, battaglie o malattie, su 100.000 uomini (`aeternum_sim exposure`). **Sono prove di bilanciamento, non ricostruzioni.**

| Scenario | Giorni | Minima / massima | Picco E | Perso |
|---|---:|---:|---:|---:|
| 1812, Mosca-Vilnius, poco rifornita, stanca | 83 | −12,7 / 6,9 | 89 | 2,28 % |
| Stessa marcia, clima di riferimento | 80 | −5,3 / 7,6 | 38 | 0,04 % |
| 1812, nutrita e fresca | 83 | −12,7 / 6,9 | 74 | 1,60 % |
| Poltava, inverno 1708-09, all'estero | 150 | −6,3 / 8,2 | 77 | 1,47 % |
| Poltava, inverno 1707-08, all'estero | 150 | −9,6 / 8,2 | 92 | 3,56 % |
| Baviera, inverno all'estero | 120 | −2,7 / 7,4 | 4 | 0 % |
| Alpi a gennaio, Torino-Vallese | 22 | −14,0 / 0,7 | 53 | 0,32 % |
| Alpi a luglio | 15 | 3,3 / 19,0 | 0 | 0 % |
| Estate andalusa | 82 | 17,1 / 34,0 | 27 caldo | 0 % |
| Bassa Mesopotamia, estate all'estero | 90 | 27,4 / 46,0 | 98 caldo | 3,29 % |
| Alto Egitto, estate all'estero | 90 | 24,9 / 40,0 | 94 caldo | 1,35 % |
| Alto Egitto, estate in patria | 90 | 24,9 / 40,0 | 46 caldo | 0 % |
| Traversata a gennaio, Novgorod-Leningrado | 12 | −8,8 / −3,5 | 20 | 0 % |
| Stessa regione, inverno all'estero | 150 | −9,1 / 5,1 | 85 | 2,95 % |
| Stessa regione, inverno in patria | 150 | −9,1 / 5,1 | 0 | 0 % |
| Jacuzia, tre mesi all'estero | 90 | −36,2 / −22,0 | 99 | 27,97 % |

**Il modello non riproduce i grandi disastri, e non è stato forzato a farlo:**

- **1812:** le perdite storiche furono enormi, ma [le cause restano intrecciate](https://www.downtoearth.org.in/science-technology/why-did-napoleons-grand-armee-perish-in-the-1812-retreat-from-moscow-study-identifies-new-culprits). Qui c'è solo l'esposizione. Le medie mensili (−12,7 °C) non contengono le ondate di gelo.
- **1709:** il Grande Gelo risulta **più mite** del 1708, per effetto delle regole. A Poltava gennaio 1709 ha −4,22 °C con `q` 0,70, gennaio 1708 −1,42 °C con `q` 0,61. La soglia 0,68 scarta il primo e accetta il secondo. Le [cronache parlano di metà dell'esercito svedese persa per freddo e fame](https://en.wikipedia.org/wiki/Battle_of_Poltava), senza separare le cause.
- **Alpi:** per [Suvorov 1799](https://en.wikipedia.org/wiki/Suvorov%27s_Swiss_campaign) le fonti lette uniscono fame, freddo e fatica, senza una quota dovuta al freddo. Non ho trovato fonti sul caldo nelle campagne mediterranee.

## 7. Campagne reali su più semi [M]

`world_1444`, 20 anni, tutte le IA.

| Seme | Battaglia | Fame | Freddo | Caldo | Uomini alla fine | Eserciti distrutti |
|---:|---:|---:|---:|---:|---:|---:|
| 1444 | 75.800 | 117.864 | 9.568 | 1.411 | 245.214 | 8 |
| 7 | 98.898 | 140.988 | 8.863 | 2.714 | 239.004 | 13 |
| 99 | 63.919 | 117.175 | 8.491 | 3.932 | 248.274 | 14 |
| 1444, sola distanza | 80.237 | 162.102 | 0 | 0 | 230.927 | 12 |

Nessun collasso. L'esposizione pesa dal 4,6 % al 6,4 % delle perdite; il tempo per giorno simulato è invariato. Spento l'ambiente, il checksum su 5 anni resta `4b79cfb8bfdf86b8`, lo stesso di prima di E4.3.

**Effetto indiretto sull'economia:** gli uomini persi si rimpiazzano con i rinforzi, che costano. Vale per ogni perdita; nessuna regola economica legge l'esposizione.

## 8. Limiti

- **Effetto basso nelle campagne:** l'IA non evita l'inverno (E4.4).
- **Medie mensili:** nessuna ondata di gelo o di caldo. La modalità `Constrained` esclude molti inverni storici, come il 1709.
- **Riparo:** dipende solo dalle linee di rifornimento; un esercito in marcia in patria non ne ha.
- **Nessuna acclimatazione:** un esercito all'estero soffre come un altro, qualunque sia la sua origine.
- **Assedianti:** sono esposti come ogni esercito fermo all'estero; le guarnigioni no. Nessun modificatore d'assedio.
- **Caldo:** solo temperatura dell'aria. Con `hurs` e `sfcWind` si potrebbero distinguere caldo umido e freddo ventoso; le formule di Wind Chill e Wet Bulb non sono state scritte, in assenza dei dati.
- **`incoherent_controller`:** indagato in [MILITARY_ENVIRONMENT_CONSOLIDATION.md](MILITARY_ENVIRONMENT_CONSOLIDATION.md): non è un errore di stato, e il confronto qui riportato all'inizio metteva a fronte semi diversi.
