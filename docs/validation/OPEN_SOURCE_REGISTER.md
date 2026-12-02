# Registro delle risorse esterne per la validazione

Risorse esaminate in E4.5.2, consultate il 5 novembre 2026. Una licenza è «verificata» solo se letta dalla fonte indicata. Nessun dataset di questo registro è distribuito con il gioco.

## Verificate

| Campo | NetworkX | Google OR-Tools | HYDE 3.3 | UCDP |
|---|---|---|---|---|
| URL | [github.com/networkx/networkx](https://github.com/networkx/networkx) | [github.com/google/or-tools](https://github.com/google/or-tools) | [landuse.sites.uu.nl/hyde-project](https://landuse.sites.uu.nl/hyde-project/) | [ucdp.uu.se/downloads](https://ucdp.uu.se/downloads/) |
| Versione | 3.6.1 | 9.15.6755 | 3.3, v1.0 (DOI `10.24416/UU01-94FNH0`); esistono 3.4 e 3.5 | Rilasci correnti |
| Tipologia | Codice | Codice | Dataset | Dataset |
| Licenza | BSD 3-Clause | Apache 2.0 | CC BY 4.0, dai metadati DataCite | CC BY 4.0, dalla pagina ufficiale |
| Uso commerciale | Consentito | Consentito | Consentito dalla licenza | Consentito dalla licenza |
| Redistribuzione | Con la nota di licenza | Con licenza e avvisi | Con attribuzione e indicazione delle modifiche | Citando le pubblicazioni indicate |
| Periodo storico | Non si applica | Non si applica | 10.000 a.C.–2023 | Dal 1946 in poi |
| Risoluzione | Non si applica | Non si applica | 5 minuti d'arco, circa 85 km² all'equatore | Per conflitto o evento |
| Affidabilità | Libreria consolidata | Libreria consolidata | Stime modellate, molto incerte per il passato; dimensioni dei file non verificate | Solo conflitti contemporanei |
| Uso in AETERNUM | **Testato**, solo esterno | **Testato**, solo esterno | **Proposto**, non scaricato | **Escluso** |

## Da verificare

| Campo | Levy, Great Power Wars 1495–1815 (ICPSR 9955) |
|---|---|
| URL | [icpsr.umich.edu/web/ICPSR/studies/9955](https://www.icpsr.umich.edu/web/ICPSR/studies/9955) |
| Versione | V1 (DOI `10.3886/ICPSR09955.v1`) |
| Tipologia | Dataset |
| Licenza | **Non verificata:** metadati DataCite senza licenza; pagina ICPSR non leggibile in automatico (HTTP 403) |
| Uso commerciale | Non verificato |
| Redistribuzione | Non verificata; dai risultati di ricerca i dati sono gratuiti per gli istituti membri di ICPSR |
| Periodo storico | 1495–1815 |
| Risoluzione | Per guerra |
| Campi noti dai metadati | Durata, gravità in morti in battaglia, estensione, magnitudo, concentrazione |
| Limiti | Solo guerre con grandi potenze su entrambi i lati e almeno 1000 morti in battaglia l'anno in media; esclude i conflitti lunghi a bassa intensità |
| Uso in AETERNUM | **Non usato**. Sarebbe utile solo come confronto statistico, consultato da chi ha accesso |

## Come sono state verificate le licenze

- **NetworkX e OR-Tools:** file di licenza dei repository e metadati PyPI.
- **HYDE 3.3:** record DataCite del DOI. La pagina del repository Yoda blocca l'accesso automatico con un controllo anti-bot, che non è stato aggirato: **prima di qualsiasi uso va riletta da una persona**, insieme alle dimensioni dei file.
- **UCDP:** pagina ufficiale dei download. Nessun dataset copre un periodo anteriore al 1946.

Citazione richiesta per HYDE: Klein Goldewijk, K., Beusen, A., Doelman, J., Stehfest, E. (2017), *Earth System Science Data*, 9, 927–953, DOI 10.5194/essd-9-927-2017. La documentazione consultata indica che per la 3.3 non c'è una pubblicazione propria.
