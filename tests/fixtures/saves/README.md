# Fixture dei salvataggi (fase 2.13)

`format26_demo_1444_VEN.json` è una **fixture controllata**, non un salvataggio scritto da una versione precedente del gioco
né la partita di un giocatore.

Come è stata prodotta (30 novembre 2026):

1. Il gioco della fase 2.13 ha avviato lo scenario `demo_1444` come Repubblica di Venezia, ha fatto avanzare il calendario
   fino al 31 gennaio 1444 e ha salvato con il comando di script `save` (formato 27).
2. Il file è stato convertito alla forma del formato 26, quella scritta prima della fase 2.13:
   - `meta.format` = 26;
   - rimossi `kind`, `name`, `play_seconds` e `integrity`;
   - `label` = `manuale`;
   - JSON compatto.

Lo stato della simulazione non è stato toccato. Il test
`SaveSystem.TheFormat26FixtureLoads` (`tests/test_save_system.cpp`) verifica che il file si carichi e venga migrato in
memoria al formato attuale, che lo stato ricostruito abbia il checksum registrato nel file e che il file resti identico
byte per byte.
