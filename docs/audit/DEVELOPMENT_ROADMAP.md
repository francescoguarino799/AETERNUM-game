# Roadmap di sviluppo (dall'audit del 29 ottobre 2026)

**Livelli di priorità:**

| Livello | Significato |
|---|---|
| P0 | impedisce di sviluppare in sicurezza |
| P1 | sistema fondamentale mancante |
| P2 | necessario per una partita completa |
| P3 | rifinitura, bilanciamento, contenuti avanzati |

**Nessuna di queste attività è stata iniziata.**

## P0 — Sviluppare in sicurezza

### P0.1 Primo commit e CI reale
- **Obiettivo:** una storia del progetto e una CI che gira davvero.
- **Motivazione:** zero commit; 230 voci in staging e 173 non tracciate vivono solo sul
  disco; la CI (`ci.yml`) non è mai partita.
- **Dipendenze:** nessuna. Serve la decisione dell'autore su che cosa includere
  (`FIRST_COMMIT_FILES.txt` è pronto).
- **Rischio:** basso. Va controllato che non entrino file grandi o con licenze incerte.
- **Completato quando:** esiste un commit iniziale su un remoto, la CI passa su
  Windows, e ogni fase successiva arriva come commit separato.
- **Test:** la suite completa in CI.

### P0.2 Collaudo di lungo periodo riproducibile
- **Obiettivo:** misurare 50–100 anni di campagna con tutti i sistemi.
- **Motivazione:** nessun equilibrio economico, politico o militare è stato osservato
  oltre i 2–5 anni; `aeternum_sim run` non misura e non controlla i bilanci.
- **Dipendenze:** autorizzazione a eseguire e a estendere `aeternum_sim`.
- **Rischio:** basso.
- **Completato quando:**
  - un `--report` scrive in JSON ogni anno le metriche del piano
    (`docs/reports/economy/piano-collaudo-lungo-periodo.md`) e i bilanci;
  - tre semi danno risultati riproducibili;
  - i criteri del piano sono valutati.
- **Test:** determinismo del report; un test breve in CI (5 anni).

### P0.3 Accumulo dei tesori
- **Obiettivo:** spese ricorrenti e impieghi del denaro, così i tesori non crescono senza
  limite.
- **Motivazione:** Venezia passa da 45 a 145 ducati in 16 mesi senza alcun impiego. Il
  problema rende inerti credito, dazi, crisi monetarie e compagnie.
- **Dipendenze:** P0.2 per misurare. Si lega al sistema militare: mantenimento in pace,
  guarnigioni, fortificazioni.
- **Rischio:** medio, perché tocca il bilanciamento di tutte le fasi.
- **Completato quando:** su 50 anni la mediana del tesoro in mesi di entrate resta in un
  intervallo dichiarato (per esempio 3–24), senza bancarotte di massa.
- **Test:** test di misura e collaudo P0.2.

## P1 — Sistemi fondamentali mancanti

### P1.1 Mercati regionali logistici
- **Obiettivo:** mercati più piccoli, costruiti attorno a città e porti e collegati dalla
  rete. Oggi sono 126 celle di 20°×15°.
- **Motivazione:** dentro una cella, Venezia e la Germania commerciano senza trasporto, e
  la cella prende il nome di una provincia lontana. È anche il fondamento della logistica
  militare.
- **Dipendenze:** P0.2.
- **Rischio:** medio: costo dei percorsi e salvataggi (migrazione dell'appartenenza ai
  mercati).
- **Completato quando:**
  - nessun mercato supera una superficie dichiarata;
  - i nomi sono quelli di un centro del mercato;
  - prestazioni sotto i 15 ms al mese.
- **Test:** quelli delle fasi 2–5 e i test di misura.

### P1.2 Guerra terrestre completa, distintiva
- **Obiettivo:** una guerra di **logistica, comando operativo e autonomia controllata**,
  non di microgestione.
- **Che cosa c'è:** reclutamento, movimento, battaglie, occupazione, morale, rinforzi,
  comandanti.
- **Che cosa manca, nell'ordine:**
  1. **Rifornimenti.** Le armate consumano cereali e armi dei mercati: la requisizione
     della fase 2 esiste già. Ricevono vettovaglie lungo i percorsi della fase 3
     (capacità, costi) con contratti della fase 4: appalti militari. Fuori dalle linee:
     logoramento.
  2. **Assedi e fortificazioni.** Oggi le capitali non si possono occupare: servono
     durata, guarnigione, fame della città, assalto.
  3. **Comando operativo.** Il giocatore assegna obiettivi a un'armata (teatro, postura,
     priorità di rifornimento); il comandante esegue con regole visibili e riferisce. Si
     dà ordini all'armata, non si muove ogni reggimento.
  4. **Obiettivi di guerra e paci negoziate:** cessioni, indennità, vassallaggi, al
     posto della sola «pace bianca».
  5. **Finanza di guerra:** prestiti, credibilità, inflazione della fase 6 come
     conseguenza naturale.
- **Dipendenze:** P0.3 (il mantenimento come spesa), P1.1 (i mercati come basi).
- **Rischio:** alto: prestazioni (percorsi giornalieri), IA, bilanciamento.
- **Completato quando:**
  - una guerra tra due grandi Stati dura in media mesi, non giorni;
  - un'armata senza rifornimenti perde uomini;
  - un assedio cade per fame o assalto;
  - una pace trasferisce province;
  - tutti i bilanci di merci e denaro restano chiusi.
- **Test:** unitari per ogni regola; guerre scriptate; determinismo; collaudo P0.2.

### P1.3 Guerra navale minima
- **Obiettivo:** flotte, controllo delle zone di mare, blocchi reali, trasporto di
  truppe.
- **Motivazione:** i blocchi navali delle fasi 3–6 sono solo una struttura.
- **Dipendenze:** P1.2 (comando delle armate), zone di mare esistenti.
- **Rischio:** medio.
- **Completato quando:** una flotta nemica in una zona chiude i collegamenti di mare
  (`set_naval_blockade`) e si può sconfiggere.
- **Test:** quelli dei blocchi della fase 3, ora con flotte reali.

### P1.4 IA strategica
- **Obiettivo:** obiettivi di medio periodo (alleanze, rivali, espansione, commercio),
  non solo regole locali.
- **Dipendenze:** P1.2.
- **Rischio:** alto.
- **Completato quando:** sul collaudo di 100 anni la mappa cambia in modo plausibile e
  nessuno Stato IA resta inerte o si suicida.
- **Test:** collaudo P0.2 con criteri di plausibilità dichiarati.

## P2 — Per una partita completa

- **P2.1 Interfaccia:**
  - correggere le incoerenze (Panoramica contro Società su religione e cultura);
  - aggiornare la legenda economica;
  - testi dei pulsanti tagliati;
  - etichetta del dono in ducati;
  - leggibilità dei testi piccoli.
  - **Completato quando:** una persona gioca un'ora e non trova dati discordanti tra schede.
  - **Test:** sessioni scriptate con screenshot di confronto e una prova umana.
- **P2.2 Dati storici:**
  - revisione umana dei 300 Stati e dei confini più importanti;
  - Stati delle Americhe (Mexica, Inca, altri);
  - eserciti iniziali.
  - **Completato quando:** almeno gli Stati principali sono «verified» da persone.
- **P2.3 Contenuti dinamici:** grandi svolte 1444–1821 come eventi con condizioni, non
  come date fisse.
- **P2.4 Equilibrio economico:** sulla base di P0.2 (credito, compagnie, dazi
  protezionistici, crisi).

## P3 — Rifiniture e avanzato

- Audio.
- Multigiocatore (oggi «non disponibile»).
- Supporto ai mod.
- Bilanciamento fine.
- Prestazioni su macchine modeste.
- Proposte di trattati da parte dell'IA.
- Monopoli coloniali.

## Il sistema militare è il prossimo?

**Sì, è il sistema fondamentale che manca di più** (12 + 5 punti della matrice, oggi
quasi a zero), **ma va preceduto da P0.1, P0.2 e P0.3, e conviene fare insieme P1.1.**

- Senza un commit e una CI non è prudente aggiungere il sistema più complesso del gioco.
- Senza un collaudo lungo non si vedono le guerre di anni.
- Senza spese ricorrenti la finanza di guerra non morde.
- Senza mercati logistici non c'è una logistica da combattere.

L'economia di AETERNUM ha già le parti per una guerra originale: percorsi con capacità,
merci, requisizioni, contratti, credito, crisi. Collegarle alla guerra è la strada per
non imitare EU4.
