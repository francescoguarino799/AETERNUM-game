# Sicurezza

## Versioni supportate

| Versione | Supportata |
|---|---|
| 0.2.x (`main`) | sì |
| precedenti | no |

## Superficie d'attacco

Il motore legge file che possono provenire da terzi: GeoJSON sorgente, file
binari `.aegeo`, definizioni di province e campagne (in futuro anche mod e
salvataggi). Principi seguiti:

- i dati sono **solo dati**: nessun file può eseguire codice;
- ogni file viene validato prima dell'uso e un file malformato produce un
  errore leggibile, non un crash;
- il lettore `.aegeo` controlla magic, versione, ogni indice e ogni conteggio
  rispetto alla dimensione reale del file, prima di allocare memoria;
- gli identificatori letti dai file sono limitati a `snake_case`;
- i dataset scaricati sono verificati con l'hash del tag upstream, le
  dipendenze con SHA-256;
- il gioco non apre connessioni di rete (solo gli script di download e CMake lo fanno).

Sono vulnerabilità, per esempio: un file che provoca esecuzione di codice,
lettura o scrittura fuori dai buffer, crash, consumo illimitato di memoria.

## Come segnalare

**Non aprire una issue pubblica.** Usa la
[segnalazione privata di vulnerabilità di GitHub](https://docs.github.com/code-security/security-advisories/guidance-on-reporting-and-writing-information-about-vulnerabilities/privately-reporting-a-security-vulnerability)
dalla scheda *Security* del repository, con versione, passi per riprodurre,
file che provoca il problema e impatto stimato. Prima risposta entro 7 giorni.
