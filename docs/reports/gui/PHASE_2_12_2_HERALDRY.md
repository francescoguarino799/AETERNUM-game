# Fase 2.12.2 — nuovi simboli e correzioni

## 1. Nove Stati europei con le loro armi documentate

Per i 37 Stati europei senza simbolo ho cercato le armi del 1444 nelle voci di Wikipedia, salvando la revisione letta, e
su Commons con ricerche mirate. Le pagine sono state lette il 30 novembre 2026.

Sette avevano un disegno libero su Commons che la ricerca della 2.10 non aveva trovato. Due ne erano senza: per loro ho
disegnato la blasonatura della fonte.

| Nazione | Simbolo | Fonte del blasone e del periodo | Immagine | Licenza | Classe |
|---|---|---|---|---|---|
| Ducato di Borbone | d'azzurro a tre gigli d'oro alla banda di rosso, stemma dello Stato | Wikipedia «Duke of Bourbon» (rev. 1386883427): «Arms of the dukes from 1410 to 1488» | Commons, *Blason duche fr Bourbon (moderne).svg* (Syryatsu) | pubblico dominio | B |
| Ducato d'Orléans | di Francia al lambello d'argento, stemma dello Stato | Wikipedia «Duke of Orléans» (rev. 1386881095): armi di Luigi I nella tabella dei duchi | Commons, *Blason duché fr Orléans (moderne).svg* (Syryatsu) | pubblico dominio | B |
| Signoria di Monaco | fusato d'argento e di rosso (Grimaldi), stemma dello Stato | Wikipedia «Coat of arms of Monaco» (rev. 1386582706) | Commons, *Blason Monaco.svg* (caricatore Henrysalome, nessun autore indicato) | CC BY-SA 3.0 | B |
| Città di Zurigo | partito in banda d'argento e d'azzurro, stemma dello Stato | Wikipedia «Zürich» (rev. 1387073398): sigillo del 1384, moneta del 1417–1418, vessillo del 1437 | Commons, *Wappen Zürich matt.svg* (regolamento dell'esercito svizzero; caricatore Sa-se) | pubblico dominio | A |
| Contea di Holstein | foglia d'ortica d'argento in campo rosso, armi degli Schauenburg (dinastia) | solo la descrizione del file | Commons, *Schaumburg Holstein Nesselblatt…svg* (BjKa) | CC BY-SA 4.0 | D |
| Contea di Ormond | d'oro al capo indentato d'azzurro, armi avite dei Butler (dinastia) | Wikipedia «Earl of Ormond (Ireland)» (rev. 1380223153); Debrett's (1968) citato dal file | Commons, *WalterArms.png* (Lobsterthermidor) | pubblico dominio | B |
| Kosača | armi dei Kosača (XV secolo), arma completa con elmo e cimiero (dinastia) | solo la descrizione del file | Commons, *Coat of arms Kosaca XV c AD p2.png* (Bratislav) | CC BY-SA 3.0 | D |
| Vallese | partito d'argento e di rosso, senza stelle, stemma dello Stato | Wikipedia «Coat of arms of Valais» (rev. 1367093651): vessillo dei vescovi di Sion dal 1220 circa, stelle dal XVI secolo | **disegno del progetto** | opera del progetto | C |
| San Marino | tre torri piumate sui tre monti, stemma dello Stato | Wikipedia «Coat of arms of San Marino» (rev. 1342761310): sigilli del XIV e XV secolo | **disegno del progetto** | opera del progetto | C |

Le scelte dei due disegni del progetto sono in [PHASE_2_12_2_AI_ASSETS.md](PHASE_2_12_2_AI_ASSETS.md).

### Candidati esaminati e scartati

| Candidato | Motivo |
|---|---|
| Crnojević (Zeta) | armi di Đurađ (1490–1496) e sigillo di Ivan (1485): successivi al 1444; uno ha anche lettere |
| Groningen | grande arma moderna con sostegni e corona |
| Norvegia, stemma moderno | corona del 1905: anacronistica |
| Friburgo | nessuna fonte leggibile sul periodo |
| Provenza e Angiò (Renato d'Angiò 1434–1453) | nessun file con licenza libera trovato |
| Gattilusi | solo monete e fotografie |
| Ordine di Livonia | nessun file pertinente |

## 2. Correzioni

- **Emblemi e sigilli su piastrina chiara.** Erano quasi invisibili sul fondo scuro dell'interfaccia: mon degli
  Ashikaga e di Ryūkyū, tamga di Aq Qoyunlu e Ramadanidi, sigilli di Moscovia, Pskov e Tver. Ora sono disegnati su una
  piastrina color pergamena (`CardSymbol::plate`, `Application::symbol_plate`): nell'intestazione dei pannelli della
  nazione e della provincia, nei riquadri di menu e barra, nella colonna delle guerre, nelle relazioni e
  nell'enciclopedia. Le immagini non sono cambiate.
- **Origine dell'immagine.** Ogni simbolo ha ora `design_type`: documento d'epoca (6), disegno moderno da fonti
  (161, compresi i 2 del progetto), originale (0). La scheda «Simbolo» del pannello ha la riga «Origine
  dell'immagine»; per i disegni del progetto la riga «Fonte» dice «AETERNUM, assets/heraldry/…svg».

## 3. Che cosa non è cambiato

- Nessun simbolo documentato è stato ridisegnato o sostituito.
- Nessuna immagine è stata cancellata: le 158 di partenza sono tutte al loro posto, con le stesse impronte.
- Il caso ungherese resta com'era alla fine della 2.12.1.
- Le decisioni umane restano 0: tutti i 167 simboli sono `pending_review`.
