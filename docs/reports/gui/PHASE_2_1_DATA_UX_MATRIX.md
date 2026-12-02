# Fase 2.1: matrice dati e UX

Rapporto principale: [PHASE_2_1_GUI_UX_AUDIT.md](PHASE_2_1_GUI_UX_AUDIT.md).

## Come leggere la matrice

**Livelli:**

| Livello | Significato |
|---|---|
| **A, disponibile** | Già letto e mostrato dall'interfaccia |
| **B, parziale** | Esiste nello stato della simulazione o in una funzione pubblica, ma non è mostrato, oppure lo è solo in parte |
| **C, non disponibile** | Non esiste nel motore. Mostrarlo richiede di modificare la simulazione |

**Colonne:**

| Colonna | Contenuto |
|---|---|
| Accesso | Campo o funzione nelle intestazioni di `src/`. Tutti i percorsi di questa matrice sono relativi a `src/` |
| Uso attuale | Dove l'interfaccia lo legge oggi |
| Schermate future | Sottofase della roadmap che lo userà |
| Manca | Che cosa non c'è |
| Dipendenze | Regole o sistemi da caricare |

**Fonte:** lettura del codice. Ogni riga è verificata (V), salvo dove è indicato D.

**Regole che, se assenti, nascondono una scheda in silenzio** (`app/panel_ui.cpp:54-75`):

| Regola | Effetto |
|---|---|
| `economy_rules_` | Economia |
| `military_rules_` | Guerra, reclutamento |
| `diplomacy_rules_` | Diplomazia, punteggio di guerra, obiettivi |
| `policy_rules_` + `merchant_rules_` | Commercio |
| `goods_rules_` / `trade_rules_` | Merci, contratti |
| `dynasty_rules_` | Corte |
| `politics_rules_` | Politica |
| `movement_graph_` | Fuga, esercito |

Il futuro pannello deve sapere distinguere «assente perché non caricato» da «assente perché vuoto».

## B.1 Nazione

| Dato | Liv. | Accesso | Uso attuale | Schermate future | Manca | Dipendenze |
|---|---|---|---|---|---|---|
| Nome | A | `world::Nation::name` (`world/campaign.hpp:47`) | `game/state_card.cpp:126`, `app/panel_ui.cpp:155` | 2.5, 2.7, 2.13 | — | campagna |
| Stemma e bandiera | A | `heraldry::Registry::find`, `Symbol::kind/role` (`heraldry/heraldry.hpp:24-27,72,123`); `game::card_symbol` (`game/emblems.hpp:29`) | intestazione `panel_ui.cpp:140-144`, barra `hud_ui.cpp:377`, mappa (C) | 2.5, 2.7, 2.10, 2.13 | Nessun simbolo «verificato»; 190 Stati con segnaposto (memoria della fase 2.8, D) | `data/heraldry/heraldry.json`, `assets/heraldry/` |
| Sovrano | A | `GameState::courts[tag].ruler` → `characters` (`sim/simulation.hpp:520,772`); `sim::ruler_of` (`sim/dynasty.hpp:80`); `Nation::head` | `panel_ui.cpp:290-304`, `state_card.cpp:133-164`, etichetta sulla mappa | 2.7, 2.10 | Ritratti: esclusi per scelta (`docs/rulers.md`) | `dynasty_rules_` |
| Dinastia | A | `Character::dynasty` → `GameState::dynasties` (`sim/simulation.hpp:498,515,774`) | Panoramica «Casata», Politica | 2.10 | Albero genealogico (NI come schermata; i dati di parentela `father` esistono, B) | idem |
| Capitale | A | `Nation::capital`, `capital_name` (`world/campaign.hpp:54`); sede spostata `CrownState::seat` (`sim/war_state.hpp:87`) | `state_card.cpp:176-182`, mappa `politics_ui.cpp:127`, `war_card.cpp:184` | 2.4, 2.6, 2.7 | — | — |
| Province possedute | A | `ProvinceState::owner` (`world/campaign.hpp:76`); `sim::provinces_held` (`sim/economy.hpp:84`) | `state_card.cpp:183-189`, `hud.cpp:69-77` | 2.5, 2.7 | — | — |
| Territori controllati | A | `ProvinceState::controller` (`world/campaign.hpp:84`); `GameState::occupations` (`sim/simulation.hpp:715`) | `hud.cpp:72-76`, scheda Guerra, tratteggio | 2.4, 2.6, 2.11 | Cessioni subite: `taken_from`, `war.ceded_from` (B) | — |
| Governo, regime | A | `Nation::government` (statico); `Polity::regime` (`sim/simulation.hpp:622`) | intestazione, Governo, Politica | 2.7, 2.10 | — | `politics_rules_` |
| Stabilità | A | `CountryEconomy::stability`, in millesimi (`sim/simulation.hpp:147`) | barra `hud.cpp:61`, Economia | 2.5, 2.7 | Storia della stabilità: `MonthRecord` contiene tesoro e voci, ma la stabilità non è verificata; D | `economy_rules_` |
| Relazioni | A | `Campaign::relations` (`world/campaign.hpp:115`); `sim::opinion` (`sim/diplomacy.hpp:73`) | Panoramica (stemmi), Diplomazia | 2.7, 2.10 | Quadro di tutte le relazioni (B: i dati ci sono) | `diplomacy_rules_` |

## B.2 Economia

| Dato | Liv. | Accesso | Uso attuale | Schermate future | Manca | Dipendenze |
|---|---|---|---|---|---|---|
| Tesoro | A | `CountryEconomy::treasury` (`sim/simulation.hpp:140`); `sim::treasury_of`, `treasury_account` (`sim/currency.hpp:90,94`) | `hud.cpp:57`, `economy_card.cpp:50` | 2.5, 2.8 | — | `economy_rules_` |
| Entrate, uscite, saldo previsti | A | `sim::forecast` → `Ledger` (`sim/economy.hpp:81`, `sim/simulation.hpp:104-106`) | `economy_card.cpp:41,60,85-100`, `hud.cpp:56` | 2.5, 2.8 | — | idem |
| Entrate e uscite effettive del mese | B | `CountryEconomy::last_month` (`sim/simulation.hpp:148`) | Solo il prototipo RmlUi (`ui_rml/hud_view.cpp:104`) | 2.5, 2.8 | Esposizione nella GUI nativa | idem |
| Voci del registro | A | `Ledger` (`sim/simulation.hpp:91-107`); per provincia `sim::province_income` (`sim/economy.hpp:94`) | `economy_card.cpp:85-99`; provincia nella mappa economica | 2.8, 2.6 | — | idem |
| Debito, bancarotta | A | `CountryEconomy::loans`, `debt()`, `bankruptcies`, `credit_until` (`sim/simulation.hpp:141,150-151,172`); `finance_loans` | `economy_card.cpp:61,79-82,281-291`, barra | 2.5, 2.8 | — | idem |
| Produzione | A | `Ledger::production`; `GoodFlow::produced` (`sim/simulation.hpp:188`) | `economy_card.cpp:89,162` | 2.8 | Per merce solo per la provincia scelta | `goods_rules_` |
| Sviluppo | A | `ProvinceEconomy::development` (`sim/simulation.hpp:83`); `total_development` | provincia `hud.cpp:148`, Economia, mappa economica | 2.4, 2.6, 2.8 | — | — |
| Investimenti | A, azione | `can_invest`, `invest_in_province`, `investment_cost`, `development_gain` (`sim/economy.hpp:86-114`); `set_rebuild_investment` (`sim/war_city.hpp:54`) | `economy_card.cpp:112-114,333,374`, `war_card.cpp:245` | 2.6, 2.8 | — | — |
| Mercati | A, parziale | `GameState::markets` → `Market`, `MarketGood` (`sim/simulation.hpp:224,682`) | `economy_card.cpp:126-143`: solo il mercato della provincia scelta | 2.8 | Totali di mercato, mappa dei mercati (B) | `goods_rules_` |
| Flussi commerciali | B | `GameState::trade_flows`, ultimo mese e non salvato; `trade_links` (`sim/simulation.hpp:684-686,249`) | Solo aggregati: collegamenti aperti e chiusi; prime 3 importazioni ed esportazioni | 2.8 | Quadro dei flussi; i dati del mese esistono, ma non dopo il caricamento (D) | `trade_rules_` |
| Merci: disponibilità, scorte, prezzi | A, parziale | `ProvinceGoods::goods` → `GoodFlow` (`sim/simulation.hpp:186-213`); `nominal_price` (`sim/goods.hpp:144`) | `economy_card.cpp:145-167`, scorte di guerra `war_card.cpp:233-237` | 2.6, 2.8 | Vista per merce e per mercato | `goods_rules_` |
| Valuta e cambio | A | `GameState::currencies` → `Currency` (`sim/simulation.hpp:118-137`); `currency_of`, `exchange_micro` (`sim/currency.hpp:69,86`) | `economy_card.cpp:46-58` | 2.8 | Storia dei cambi `Currency::rates` (B); nessuna azione monetaria (C) | `currencies` |
| Serie storiche | B | `CountryEconomy::history`, 24 `MonthRecord` (`sim/simulation.hpp:109,149`); `province_history`, fino a 96 voci (`:783`) | Tesoro: solo il primo e l'ultimo (`economy_card.cpp:63-67`). Provincia: grafico nel modo Evoluzione (`thematic.cpp:298-342`) | 2.8, 2.6 | Grafici; il modello `card.charts` esiste già (`panel_ui.cpp:473`) | — |
| Economia privata, dogane, mercanti, contratti, crisi | A | `private_money`, `customs`; `merchants`, `contracts`, `crises` (`sim/simulation.hpp:143,155,688-701`) | `economy_card.cpp:69,216-319`, `trade_policy_card.cpp:43-53` | 2.8 | — | `merchant_rules_` |

## B.3 Militare

| Dato | Liv. | Accesso | Uso attuale | Schermate future | Manca | Dipendenze |
|---|---|---|---|---|---|---|
| Eserciti | A | `GameState::armies` → `Army` (`sim/simulation.hpp:388,703`) | Mappa `army_ui.cpp:179-192`, `miniature_ui.cpp`; pannello `army_ui.cpp:368+` | 2.4, 2.9 | Elenco di tutti gli eserciti (B: i dati ci sono) | `military_rules_` |
| Dimensione | A | `Army::men()`, `regiments`; limite `regiment_limit` (`sim/military.hpp:297`) | `army_ui.cpp:291`, `hud.cpp:78-89`, `economy_card.cpp:180-189` | 2.5, 2.9 | — | idem |
| Composizione | A | `Regiment::type, men, max_men, morale, experience` (`sim/simulation.hpp:379-386`) | `army_ui.cpp:381-400` | 2.9 | Esperienza non mostrata (B) | idem |
| Comandanti | A | `GameState::commanders` (`sim/simulation.hpp:422,708`) | `army_ui.cpp:292,408`, `economy_card.cpp:197-204` | 2.9 | Scelta del comandante: oggi è il primo libero | idem |
| Movimenti e percorsi | A | `ArmyOrder::path, destination, pace` (`sim/simulation.hpp:367-374`); `plan_route`, `days_to_arrival` (`sim/military.hpp:325,378`) | `army_ui.cpp:108-112,424-428,610-616` | 2.4, 2.9 | Tappe intermedie, ordini a più eserciti (NI nell'interfaccia) | `movement_graph_` |
| Province occupate | A | `GameState::occupations` (`sim/simulation.hpp:466,715`) | `hud.cpp:149-153`, scheda Guerra, tratteggio | 2.4, 2.11 | — | — |
| Assedi | A | `Occupation::fortified`; `siege_view`, `forecast_siege` (`sim/military.hpp:261,264`) | `war_ui.cpp`, `hud.cpp:167-175`, `war_card.cpp:168` | 2.11 | — | — |
| Battaglie | A | `GameState::battles` (`sim/simulation.hpp:432,713`) | `war_ui.cpp:133-266` | 2.11 | — | — |
| Manodopera | **C** | Non esiste. `ProvinceState::base_manpower` (`world/campaign.hpp:82`) è letto e mai usato | Nessuno (`game/hud.hpp:7`) | — | Va dichiarata assente | motore |
| Reclutamento | A | `GameState::recruitments` (`sim/simulation.hpp:414,706`) | `economy_card.cpp:191-196,351-355` | 2.9 | Annullamento oltre i primi 3 (limite della GUI) | — |
| Rifornimento, fatica, esposizione | A | `Army::supply_permille, fatigue, exposure, campaign`; `army_campaign_view` (`sim/military.hpp:358`) | `army_ui.cpp:299,433-443` | 2.9 | — | — |
| Perdite per causa | B | `GameState::losses_by_cause` (`sim/simulation.hpp:724-727`) | Nessuno | 2.9, 2.11 | Esposizione | — |
| Forze navali | **C** | Nessuna flotta; solo `naval_blockades`, da scenario (`sim/simulation.hpp:685`, `sim/trade.hpp:138-142`) | «N chiusi per blocco navale» (`economy_card.cpp:142`) | — | Va dichiarato assente | motore |

## B.4 Diplomazia e politica

| Dato | Liv. | Accesso | Uso attuale | Schermate future | Manca | Dipendenze |
|---|---|---|---|---|---|---|
| Relazioni e opinione | A | `sim::opinion` → `Opinion{total, parts}` (`sim/diplomacy.hpp:68-74`); `opinion_events` | `diplomacy_card.cpp:37-39` | 2.10 | Matrice o mappa dell'opinione (B) | `diplomacy_rules_` |
| Alleanze | A | relazioni `alliance`; `allies_of` (`sim/diplomacy.hpp:83`) | `diplomacy_card.cpp:43-47` | 2.10 | — | idem |
| Vassalli e subordinati | A | relazioni `vassal`, `tributary` ecc.; `Nation::overlord`, statico | `state_card.cpp:206,214-221` | 2.7, 2.10 | Un vassallo creato in partita esiste solo in `relations` | — |
| Unioni personali | A | `GameState::crown_unions` (`sim/war_state.hpp:101`); `union_of`, `crown_tie` (`sim/succession.hpp:18,28`) | `war_card.cpp:109-117` | 2.10 | Nella scheda Guerra, non in Corte | `dynasty_rules_` |
| Tregue | A | `GameState::truces` (`sim/simulation.hpp:484,765`) | `diplomacy_card.cpp:48-52` | 2.10, 2.11 | — | — |
| Dichiarazioni di guerra | A, azione | `can_declare_war` (`sim/military.hpp:173`); `war_goal_options`, `can_declare_for` (`sim/war_goals.hpp:20-21`) | `economy_card.cpp:480-486`, `war_card.cpp:57` | 2.11 | Conferma; casus belli (C) | `diplomacy_rules_` |
| Trattati | A | `GameState::treaties` → `Treaty::type` (`sim/simulation.hpp:640-646`) | `diplomacy_card.cpp:55-75`, `trade_policy_card.cpp:91-117` | 2.10, 2.8 | — | — |
| Sovrani ed eredi | A | `Court` (`sim/simulation.hpp:520`); `ruler_of`, `heir_of`, `succession_line` (`sim/dynasty.hpp:80-87`) | `panel_ui.cpp:290-322`, Corte | 2.10 | — | `dynasty_rules_` |
| Reggenze | A | `CrownState::regency, regent` (`sim/war_state.hpp:89-90`) | `war_card.cpp:122-124,187-190` | 2.10 | Spostamento in Corte | — |
| Dinastie e personaggi | A | `GameState::dynasties`, `characters`; `political` → `PoliticalProfile` (`sim/simulation.hpp:530,773-774`) | `politics_card.cpp:59-152` | 2.10 | — | `politics_rules_` |
| Fazioni | A | `Polity::factions` (`sim/simulation.hpp:557`) | `politics_card.cpp:248-263` | 2.10 | — | idem |
| Corpi politici | A | `Polity::bodies` → `PoliticalBody`, `Seat` (`sim/simulation.hpp:573-586`) | `politics_card.cpp:161-172,204-246` | 2.10 | `last_election` (B) | idem |
| Governo, società, crisi, rivoluzione, storia | A | `Polity::government, society, crisis, revolution, history` (`sim/simulation.hpp:621-637`) | `politics_card.cpp:175-317` | 2.10 | — | idem |
| Contese per il trono | A | `GameState::contests` (`sim/war_state.hpp:106`); `throne_pressure` (`sim/succession.hpp:36`) | `war_card.cpp:118-128` | 2.10 | Ex sovrani `former_rulers` (B) | — |
| Prigionieri | A | `GameState::prisoners` (`sim/war_state.hpp:119`) | `war_card.cpp:205-216` | 2.11 | — | — |
| Cronologia diplomatica | A | `diplomatic_history`; `pair_history` (`sim/diplomacy.hpp:150`) | `diplomacy_card.cpp:88-100`, ultime 10 | 2.10 | Cronologia completa | — |
| Punteggio, stanchezza, risolutezza | A | `war_record`, `negotiating_score`, `war_weariness`, `war_resolve` (`sim/war_peace.hpp:16-35`) | `war_card.cpp:133-142` | 2.11 | Grafico o barra | — |
| Proposte dell'IA e offerte di pace | A | `GameState::proposals` (`sim/simulation.hpp:648`); `peace_offers` (`sim/war_state.hpp:44`) | `diplomacy_card.cpp:77-86`, `war_card.cpp:145-156` | 2.5, 2.12, 2.10, 2.11 | Casella dei messaggi; avviso dell'offerta di pace | — |

## B.5 Mappa e territorio

| Dato | Liv. | Accesso | Uso attuale | Schermate future | Manca | Dipendenze |
|---|---|---|---|---|---|---|
| Province | A | `WorldMap::provinces` (`world/world_map.hpp:38,110`) | disegno e selezione (`game/map_query.hpp`) | 2.4, 2.6 | — | `world.aegeo` |
| Proprietari e controllori | A | `ProvinceState::owner/controller` | modo politico, `hud.cpp:127-130` | 2.4, 2.6 | — | — |
| Confini | A | derivati dai proprietari; `Changes::owners` (`app/application.cpp:232`) | mappa politica | 2.4 | — | — |
| Terreni | B | `ProvinceEnvironment::terrain` (`world/environment.hpp:60-93`) | Solo il raster visivo; i numeri non sono mostrati | 2.6 | Composizione del terreno per provincia | `environment.aeenv` |
| Fiumi | A, visivo | strati `rivers_50m/10m` (`world/world_map.hpp:27-28`) | `show_rivers_` | 2.4 | — | — |
| Coste | A | `ProvinceEconomy::coastal`; `SeaZoneRecord::coasts` | `hud.cpp:148` | 2.6 | — | — |
| Rilievo e altitudine | A visivo / B dati | raster del rilievo; `ElevationStats` (`world/environment.hpp:45-57`) | rilievo ombreggiato | 2.4, 2.6 | Valori per provincia | — |
| Città | A | `GameState::cities` (`sim/war_state.hpp:68`); `urban_class`, `city_tier` (`sim/war_city.hpp:19-25`) | `war_card.cpp:228-247` | 2.6, 2.11 | — | — |
| Capitali | A | `Nation::capital` | `politics_ui.cpp:127-170` | 2.4 | — | — |
| Regioni o Stati amministrativi | C nel gioco | solo `Nation::region`, una stringa | `state_card.cpp:200` | — | — | — |
| Occupazioni | A | vedi B.3 | tratteggio | 2.4 | — | — |
| Mari e navigazione | A, visivo | `WorldMap::sea_zones`, `straits`, `SeaLink` (`world/world_map.hpp:62-95`) | `sea_ui.cpp`, modo di sviluppo | 2.4 | Gli eserciti non attraversano il mare (`sim/movement_graph.hpp:4-5`) | — |
| Mappa dei mercati | B | `Market::lat_milli/lon_milli`, `provinces`; `TradeLink` | Nessuno | 2.4, 2.8 | Modo di mappa | `goods_rules_` |
| Modi di mappa | A | `MapMode` (`render/terrain_style.hpp:8`) | `app/thematic_ui.cpp` | 2.4 | — | `data/rules/map_modes.json` |

## B.6 Partita

| Dato | Liv. | Accesso | Uso attuale | Schermate future | Manca | Dipendenze |
|---|---|---|---|---|---|---|
| Data | A | `GameState::date()` (`sim/simulation.hpp:789`) | `hud_ui.cpp:349` | 2.5 | — | — |
| Velocità e pausa | A | `SimulationClock` (`sim/clock.hpp:41-58`), `data/rules/time.json` | `hud_ui.cpp:312-366`, tasti | 2.5 | — | — |
| Salvataggi | A | `write_save`, `list_saves`, `load_save`, `read_save_info`, `SaveMeta` (`sim/save.hpp:31,46-62`) | F5, salvataggio automatico, liste del menu e della schermata iniziale | 2.3, 2.13 | Nome, cancellazione, sovrascrittura | — |
| Caricamento | A | `Application::load_game` (`app/application.cpp:183`) | menu, schermata iniziale | 2.13 | — | — |
| Scenari | A | `data/campaigns/world_1444`, `demo_1444`; `list_scenarios` | `start_ui.cpp:75,319` | 2.13 | Descrizione storica dello scenario (C nei dati) | — |
| Eventi | A parziale / C | eventi di corte Lua (`data/scripts/court.lua`, 4 eventi; `sim/court_events.hpp:26`); `GameState::schedule`, `Simulation::upcoming` (`sim/simulation.hpp:847`) | solo righe `court_event` del registro | 2.12 | Eventi a scelta (C); calendario dei prossimi eventi (B) | — |
| Notifiche e registro | A | `GameState::log` (`sim/simulation.hpp:673`); `notices`, `recent_notices` (`sim/journal.hpp:28,31`) | registro J (14 righe), avvisi | 2.5, 2.12 | Registro completo, filtri; elenchi dei tipi incompleti (`sim/journal.cpp:18-28`) | — |
| Storia e statistiche della partita | B / C | `war_stats`, `logistics_stats`, `telemetry` solo diagnostici e non salvati; contatori `days_run` ecc. (`sim/simulation.hpp:674,731-734`) | Nessuno | 2.12 o successiva | Statistiche salvate (C) | — |
| Scelta del giocatore | A | `GameState::player` (`sim/simulation.hpp:665`) | `start_ui.cpp:108,162-169` | 2.13 | — | — |
| Tecnologia | **C** | Nulla in `sim`, `world`, `data/rules` | Nessuno | — | Sistema intero | motore |

## Azioni del giocatore

Sono tutte funzioni che restituiscono `ActionResult`, e quasi tutte hanno un controllo `can_*`. «GUI» indica dove l'interfaccia le chiama oggi.

| Area | Azione (intestazione) | GUI | Schermata futura |
|---|---|---|---|
| Economia | `set_tax_level`, `take_loan`, `repay_loan`, `invest_in_province` (`sim/economy.hpp:113-116`) | `game/economy_card.cpp:371-374` | 2.8, 2.6 |
| Economia | `found_company`, `lend`, `sign_contract`, `cancel_contract` (`sim/merchants.hpp:95-111`) | `economy_card.cpp:406-416` | 2.8 |
| Economia | `merchants::repay` (`sim/merchants.hpp:102`) | **nessuna** | 2.8 |
| Commercio | `set_tariff`, `grant_concession`, `revoke_concession`, `propose_trade_treaty`, `end_trade_treaty` (`sim/policy.hpp:68-87`) | `trade_policy_card.cpp:184-197` | 2.8 |
| Militare | `recruit`, `cancel_recruitment`, `hire_commander` (`sim/military.hpp:303-319`) | `economy_card.cpp:382-390` | 2.9 |
| Militare | `assign_commander`, `remove_commander`, `split_army`, `merge_armies`, `disband`, `order_move`, `cancel_order`, `set_march_pace`, `enter_quarters`, `leave_quarters`, `prepare_campaign` | `app/army_ui.cpp:537-616` | 2.9 |
| Militare | `detach_regiment`, `order_return` (`sim/military.hpp:193,315`) | **nessuna** | 2.9 |
| Guerra | `declare_war_on`, `declare_war`, `declare_war_for`, `propose_peace`, `make_peace`, `offer_peace`, `answer_peace_offer` | `economy_card.cpp:392-393`, `war_card.cpp:281-337` | 2.11 |
| Guerra | `stay_in_capital`, `flee_capital`, `ransom_prisoner`, `order_scorch`, `cancel_scorch`, `set_rebuild_investment` | `war_card.cpp:339-362` | 2.11 |
| Diplomazia | `propose_alliance`, `break_alliance`, `send_gift`, `propose_pact`, `break_pact`, `propose_marriage`, `denounce`, `declare_embargo`, `lift_embargo`, `answer_proposal` | `economy_card.cpp:394-438` | 2.10 |
| Politica | `political_action` (`concede`, `appoint`, `repress`, `centralize`, `elections`, `coalition`; `sim/politics.hpp:142-143`) | `app/panel_ui.cpp:577` | 2.10 |
| Politica | `start_uprising`, `change_regime` (`sim/politics.hpp:148,152`) | **nessuna**: solo regole | — |
| Corona | `incorporate` (`sim/succession.hpp:26`) | `war_card.cpp:319` | 2.10 |
| Corona | `unite_crowns`, `dissolve_union`, `force_abdication` (`sim/succession.hpp:22-23,50`) | **nessuna**: regole o clausole di pace | — |
| Navale | `set_naval_blockade`, `lift_naval_blockade` (`sim/trade.hpp:141-142`) | **nessuna**: non esistono flotte | — |
| Partita | `write_save`, `load_save`, `list_saves` (`sim/save.hpp`) | F5, menu, schermata iniziale | 2.3, 2.13 |

## Dati e funzioni che mancano alla GUI senza modificare il motore

Sono di livello B: si possono esporre nella GUI senza toccare la simulazione.
1. Consuntivo del mese e storia di 24 mesi, per i grafici dell'economia.
2. Flussi commerciali del mese, totali di mercato e mappa dei mercati.
3. Perdite per causa, esperienza dei reggimenti.
4. Terreno e altitudine per provincia.
5. Cessioni subite, ex sovrani, ultima elezione.
6. Calendario dei prossimi eventi.
7. Registro completo con filtri.
8. Elenco di tutti gli eserciti e quadro delle relazioni.
9. Funzioni d'azione senza pulsante: `detach_regiment`, `merchants::repay`.

## Da dichiarare assente nella GUI (livello C)

Mostrarli richiede di modificare la simulazione, fuori dalla fase 2.
- Tecnologia;
- manodopera;
- flotte e trasporti navali;
- eventi a scelta;
- statistiche di partita salvate;
- casus belli e rivendicazioni;
- politica monetaria;
- ritratti, esclusi per scelta.

## Testi superati che contraddicono i dati

Ogni testo va corretto nella sottofase della sua schermata.

| File | Testo | Sottofase |
|---|---|---|
| `game/thematic.cpp:145,239` | «Commercio: non simulato» | 2.4 |
| `app/hud_ui.cpp:431` | Diplomazia «Rapporti politici registrati nello scenario» | 2.5 |
| `ui_rml/hud_view.cpp:178` | «Diplomazia: non implementata» | Prototipo |
| `app/politics_ui.cpp:69` | «Mondo al 1º gennaio 1444 … tutte in bozza» | 2.4 |
| `game/state_card.cpp:148` | «il sovrano del 1444» | 2.7 |
| `app/menu_ui.cpp:755` | Verifica fissa nell'enciclopedia | — |
| `app/application.cpp:996` | «1-6: mappe» | 2.3 |
