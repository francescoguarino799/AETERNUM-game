# Valute nazionali (fase commerciale 1)

Ogni Stato ha una propria valuta. Il suo tesoro, i suoi prestiti e i suoi
pagamenti sono tenuti in quella valuta.

Le regole dell'economia restano nella **moneta di conto** della simulazione, il
*ducato di conto* (simbolo `d.c.`):
- costi di investimento, reclutamento e comandanti;
- entrate per sviluppo;
- interessi;
- doni;
- soglie dell'IA.

Una regola si converte nella valuta dello Stato quando tocca un tesoro.

Questa fase non introduce merci, prezzi, mercati, rotte né popolazione.

Codice: `src/sim/currency.hpp/.cpp`. Dati: `data/rules/currencies.json`. Test:
`tests/test_currency.cpp`.

## Convenzione

- Il **cambio** di una valuta (`rate_micro`) è il numero di milionesimi di ducato
  di conto che vale una sua unità:
  - `1 000 000` significa alla pari;
  - `992 343` significa che un fiorino vale 0,992343 d.c.
- Tra due valute: **1 unità di A = rate(A) / rate(B) unità di B**.
  - Ogni conversione passa per la moneta di conto (`convert`, `exchange_micro`).
  - Nell'interfaccia un cambio si scrive con tutte e due le valute:
    `1 fior. = 0,9923 d.c.`.
- Tre valori distinti:
  - **valore nominale**: il numero scritto, per esempio 100 fiorini;
  - **valore di cambio**: il cambio, `rate_micro`;
  - **potere d'acquisto**: `price_level`. Dalla fase 2 segue il cambio con
    ritardo e agisce sui prezzi nominali dei mercati ([goods.md](goods.md)).
- **Nessuna somma tra valute diverse.**
  - `Amount {valore, valuta}` porta con sé la sua valuta.
  - `add` rifiuta due valute diverse, e anche una valuta insieme alla moneta di
    conto.
  - Per sommare bisogna prima convertire.
- **Aritmetica**:
  - solo interi a 64 bit;
  - `muldiv(a, b, c)` calcola `a·b/c` con la moltiplicazione scomposta, così non
    trabocca;
  - arrotonda al più vicino, con le metà lontano da zero;
  - satura agli estremi di `Money`;
  - un cambio non scende mai sotto 1;
  - nessun numero in virgola mobile nella simulazione, quindi il risultato è
    deterministico.

## Identità di una valuta

| Campo | Significato |
|---|---|
| `id` | stabile: `cur_<TAG>`; due Stati con lo stesso nome hanno identità diverse |
| `issuer` | lo Stato che la emette |
| `name`, `plural`, `symbol` | nome e simbolo |
| `unit` | che cosa è un'unità (moneta d'oro, moneta di conto, ...) |
| `standard` | `gold`, `silver`, `money_of_account` o `unknown` |
| `metal`, `fine_mg` | metallo e milligrammi di fino, **solo se documentati** |
| `valuation` | `metal`: il cambio viene dall'oro documentato; `conventional`: alla pari, per convenzione |
| `status` | `documented`, `named` (nome storico, valore non documentato) o `fallback` |
| `sources`, `notes` | fonti e limiti del dato |
| `intrinsic_micro`, `rate_micro` | valore dal metallo o dalla convenzione; cambio attuale |
| `credibility` | fiducia nell'emittente, in millesimi |
| `rates` | storia annuale dei cambi (al massimo 24 voci) |
| `price_level` | livello dei prezzi: dalla fase 2 ogni anno un terzo della distanza da 1000 × intrinseco / cambio; agisce sui prezzi dei mercati |
| `seigniorage` | **preparato**, non agisce ancora |

### Catalogo

| Stato | Valuta | Stato del dato | Cambio iniziale | Fonte |
|---|---|---|---:|---|
| VEN | ducato (duc.) | documented: 3,545 g d'oro al 99,47%, cioè 3526 mg fini | 1,000000 | [Ducat](https://en.wikipedia.org/wiki/Ducat) |
| FIR | fiorino (fior.) | documented: 3,499 g d'oro fino | 0,992343 | [Florentine florin](https://en.wikipedia.org/wiki/Florentine_florin) |
| UNG | fiorino ungherese (fior.ung.) | documented: 3,53133 g al 98,6%, cioè 3482 mg; contenuto non datato al 1444 | 0,987521 | [Hungarian ducat](https://en.wikipedia.org/wiki/Hungarian_ducat) |
| OTT | akçe (akç.) | named: circa 0,85 g d'argento nel 1450–60 | 1 (convenzionale) | [Akçe](https://en.wikipedia.org/wiki/Akçe) |
| FRA | lira tornese (l.t.) | named, moneta di conto | 1 (convenzionale) | [French livre](https://en.wikipedia.org/wiki/French_livre) |
| ING | lira sterlina (£) | named, moneta di conto | 1 (convenzionale) | [Pound sterling](https://en.wikipedia.org/wiki/Pound_sterling) |
| CAS | maravedí (mrs.) | named, moneta di conto | 1 (convenzionale) | [Maravedí](https://en.wikipedia.org/wiki/Maravedí) |
| altri 293 | «moneta di conto di {Stato}», simbolo = tag | fallback | 1 (convenzionale) | nessuna |

#### Perché solo l'oro ha un cambio dal metallo

Non è stata trovata una fonte verificabile per il rapporto oro/argento del XV
secolo. Ricavarne uno sarebbe un dato inventato. Per questo:
- l'akçe porta il suo contenuto d'argento documentato, ma vale per convenzione un
  ducato di conto;
- le monete di conto (lira tornese, lira sterlina, maravedí) valgono anch'esse un
  ducato di conto per convenzione.

L'interfaccia lo dice («valore non documentato, cambio convenzionale»).

#### Le monete di ripiego

Le monete di ripiego non sono mai presentate come storiche:
- il nome dice che sono monete di conto;
- non hanno fonti;
- la scheda le chiama «moneta di conto del gioco».

Aggiungere una valuta vera significa aggiungere una voce al catalogo, con la sua
fonte. Il caricamento rifiuta:
- voci senza fonte;
- un cambio dal metallo per un metallo diverso dall'oro, o senza contenuto
  documentato.

## Cambi

Il cambio si aggiorna una volta l'anno (sistema `currencies`, fase `Yearly`):
- nessun cambio giornaliero;
- nessun numero casuale.

Ogni anno la credibilità dell'emittente si muove di un terzo verso un
obiettivo. L'obiettivo usa solo ciò che l'economia esistente conosce:

```
obiettivo = 700
          + 40 × punti di stabilità
          − 120 × anni di entrate in debito (al massimo 360)
          − 300 se il credito è chiuso dopo una bancarotta
          − 100 se il tesoro è in arretrato
          (limitato a 0..1000)
cambio = valore intrinseco × (1000 + (credibilità − 700) × 500 / 1000) / 1000
```

Una variazione di credibilità di 100 sposta quindi il cambio del 5%. Tutti i
parametri sono in `data/rules/currencies.json`.

Quando il cambio scende, un tesoro tenuto nella valuta perde valore reale, e i
costi delle regole costano più unità.

In una campagna senza scosse i cambi restano quasi fermi:
- la stabilità tende a zero;
- pochi Stati si indebitano.

È il comportamento atteso con i soli fattori oggi simulati.

## Dove si converte

| Punto | Unità |
|---|---|
| chiusura del mese | registro (`last_month`) in d.c.; saldo convertito nella valuta e sommato al tesoro; la storia mensile (`history`) è in valuta |
| interessi | calcolati sul debito riportato in d.c. |
| prestiti (`loan_size`, forzati e volontari) | nella valuta |
| investimento, reclutamento, rimborso dell'addestramento, comandanti, doni | costo delle regole convertito nella valuta di chi paga (il dono non accredita nulla al destinatario, come prima) |
| IA economica e militare, soglia di guerra (`ai_war_min_treasury`) | tesoro riportato in d.c. (`treasury_account`) |
| eventi di corte (`ctx.treasury`), indicatore «debito» della politica | in d.c. |
| classifica di `aeternum_sim run`, esportazione | in d.c.; l'esportazione aggiunge `currency` e `treasury_account` |
| scheda Economia, HUD | tesoro e debito nella valuta con il simbolo; equivalente in d.c. e cambio dichiarato; entrate e uscite in d.c. |

Nessun sistema trasferisce denaro tra due Stati. La conversione tra valute serve
oggi solo a resoconti, interfaccia e test.

Senza `currencies.json`, e nei test e negli studi che non installano le valute,
ogni conversione è l'identità: l'economia si comporta esattamente come prima.

## Salvataggi

**Formato 10:**
- `state.economy.currencies` contiene le valute per id, con la storia dei cambi;
- `state.economy.countries.<tag>.currency` contiene l'id della valuta.

**Migrazione 9 → 10.** Il passo di migrazione non trasforma nulla.
`install_currencies` trova la partita senza valute e:
1. le costruisce dalla campagna;
2. converte **una volta** tesori, prestiti, storia mensile e pagamenti degli
   addestramenti, dai ducati di conto alla valuta, al cambio iniziale.

La ricchezza in d.c. resta la stessa, salvo l'arrotondamento: un millesimo.

Un salvataggio di formato 10 si ricarica senza ricostruire né riconvertire
nulla.

**Checksum.** Include:
- valuta di ogni Stato;
- id, emittente, valore intrinseco, cambio e credibilità di ogni valuta.

Una partita senza valute ha quindi la stessa checksum di prima, e un salvataggio
di formato 9 si legge identico.

## Politica monetaria: solo strutture

Campi preparati, che non agiscono ancora:
- `seigniorage`: signoraggio;
- `standard`, `metal`, `fine_mg`: base per coniazione, cambi di standard,
  svilimento e riforme;
- `credibility` e `rates`: base per inflazione e crisi di fiducia.

Moneta fiduciaria e riserve metalliche non sono modellate.

## Rapporto oro/argento

Lo schema dei dati è pronto: `metal_ratios` in `currencies.json`. Ogni voce
contiene valore, anno di inizio e di fine, Stati a cui si applica, contesto,
fonte e licenza.

Una valuta d'argento con `valuation: "metal"` prende il cambio dal suo contenuto
d'argento solo se un rapporto copre il suo Stato e l'anno d'inizio. Altrimenti
resta convenzionale e la nota lo dice. I tassi esistenti non vengono riscritti:
un salvataggio tiene i propri cambi.

**L'elenco è vuoto.** La ricerca del 28 ottobre 2026 non ha trovato un valore
verificabile per il 1444:
- risulta solo un riassunto di seconda mano, che cita J. H. Munro, «Medieval
  Monetary Problems: Bimetallism and Bullionism», *Journal of Economic History*
  43/1 (1983), 294–298;
  - quel riassunto riporta cifre del XIV secolo, non del 1444;
  - il testo completo è a pagamento, e il PDF trovato è una scansione senza
    testo leggibile, quindi non ho potuto verificare le cifre;
- per il XV secolo servirebbe la tabella di Spufford, *Money and its Use in
  Medieval Europe* (1988), non consultata.

Il meccanismo è provato nei test con un valore ipotetico dichiarato tale.

## Limiti

- Contenuti metallici da Wikipedia:
  - il ducato è stabile dal 1284 e il fiorino dal 1252, quindi validi anche nel
    1444;
  - il ducato ungherese non è datato.
- Nessun rapporto oro/argento documentato (vedi sopra): le valute d'argento e di
  conto sono convenzionali.
- Credibilità e cambio sono regole di gioco, non dati storici.
