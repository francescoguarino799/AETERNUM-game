# Priorità 2 — Verifica nel gioco

## 1. Come

`artifacts/phase-p2-national-identity/scripts/p2_views.txt`, lanciato da `runp2.sh` sulla build Release finale, a quattro
dimensioni (1280×720 al 150 %, 1366×768 al 120 %, 1920×1080 al 100 %, 2560×1440 al 150 %).
- Finestra nascosta; una cartella dei salvataggi nuova per ogni esecuzione, mai quella del giocatore.
- 4 esecuzioni, exit 0, 0 errori dello script; 112 schermate in `screenshots/`.
- **Il 125 % non è stato provato**: la scala non ha quel passo; 1366×768 usa il 120 %.

## 2. Caricamento (il conteggio del gioco)

Il comando `heraldry inventory` dentro la partita, a ogni dimensione:

> 300 nations, 300 with a symbol shown, 300 loaded as textures, 0 failed, 300 distinct files; at war in 1444: 28, of them
> 0 without a symbol; provisional marks 0, nations with nothing to show 0

(`screenshots/<dimensione>_inventory.csv`, una riga per nazione).

## 3. Matrice delle schermate

| Schermata | Che cosa mostra | Area |
|---|---|---|
| p01, p02 | elenco della nuova partita filtrato per «Sultanato» e per «Regno»: storici e originali insieme | tutte |
| p03 | Kantō (Kamakura kubō), senza territorio: mon | Asia orientale |
| p04 | Haudenosaunee, senza territorio: insegna rotonda | Nord America |
| p05 | Dotawo: vessillo | Nubia |
| p06, p07 | Ming nella scheda della nuova partita, poi giocato: barra superiore e pannello (sigillo quadrato) | Asia orientale |
| p08 | scheda Guerra di Ming: il nemico con il suo emblema | |
| p09 | scheda «Simbolo» di Ming: originale dichiarato, motivo, concetto, revisione, fonte, licenza | |
| p10–p13 | emblemi sopra i nomi sulla mappa: Africa, India, Sud-est asiatico, Ande | 4 aree |
| p14, p14b | Mali: vessillo e la sua scheda «Simbolo» | Africa subsahariana |
| p15–p24 | pannello di Inca, Joseon, Grande Orda (tamga), Provenza (scudo), Mewar (pennone), K'iche' (insegna su asta), Vjatka (sigillo rotondo), Tu'i Tonga, Etiopia, Confederazione svizzera | 10 aree |
| p25, p25b, p26 | Venezia e Impero ottomano: simboli storici invariati, la scheda «Simbolo» storica | Europa, Medio Oriente |

## 4. Che cosa ho guardato (io, Claude, non una persona)

| Immagine | Esito |
|---|---|
| p07 e p09 a 1920×1080 | intestazione «Emblema originale AETERNUM · non storico · in attesa di revisione»; la scheda «Simbolo» non mostra alcuno stato storico, periodo o fonte d'epoca |
| p25b a 1280×720 | Venezia: «Bandiera di guerra · periodo incerto · candidato, certezza bassa», come prima della Priorità 2 |
| p10 a 1920×1080 | Mali, Air, Tunjur, Etiopia, Ajuran, Mutapa con i loro originali sopra il nome; Marinidi, Hafsidi e Mamelucchi con i loro simboli storici; nessuno coperto |
| p02 a 1366×768 | elenco: Ahom, Bulala, Benin, Kongo con originali leggibili alla misura della riga; i «Consigliati» restano solo simboli documentati |
| p17 a 1280×720 | tamga della Grande Orda sulla piastrina di pergamena, leggibile; didascalia completa |
| p03 a 2560×1440 | mon di Kantō grande e piccolo, nazione senza territorio, didascalia corretta |
| foglio di tutti i 158 originali (`original_emblems/sheet_all.png`), più volte | tutti diversi; i difetti visti nelle prime versioni sono stati corretti (`PHASE_P2_MISSING_EMBLEMS.md`, 3.3) |
| pagina di revisione (`review/review_page_screenshot.png`) | schede leggibili, immagine alle misure dell'interfaccia, decisioni non preselezionate |

## 5. Limiti

- Uno sguardo di un assistente non è una revisione umana: la qualità visiva degli originali va giudicata da una persona
  (blocco 5 della pagina di revisione).
- La scala mondiale della mappa non mostra emblemi (sotto i 15 px dei nomi, regola invariata dalla fase 2.8): gli
  originali compaiono come tutti gli altri simboli.
