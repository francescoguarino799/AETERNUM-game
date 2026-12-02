#!/usr/bin/env python3
"""How much grain an army could get at best, against what AETERNUM gave it: a reference, never a behaviour to copy.

    python supply_flow.py GRAPH.json REPORT.json [--json OUT.json]
    python supply_flow.py --example

Google OR-Tools, minimum cost flow, on a snapshot of the world. For each army outside its lands, in one snapshot at a time:
    sources  provinces within the reach (days of march), holding grain above a month of their people's needs, half of it;
    sinks    the armies, for one month's ration;
    arcs     the land graph, cost = days.
Two versions: the engine's own limit (same market, held by the state or its enemies), and the same without the limit of the
market. Their difference says what that limit costs. The transport capacity of the arcs is left out: there is no data for it,
so the result is an upper bound. The stock read is that of a snapshot, after the month's requisitions.
"""
import json
import pathlib
import sys as _sys
_sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # an embedded Python does not add it
import sys

import networkx as nx
from ortools.graph.python import min_cost_flow

from logistics_network import enemies_of, holder_map, load_graph

RATION_PER_1000 = 10000   # milli-tonnes a month: campaign.ration_t_per_1000
REACH_DAYS = 7            # supply.regional.reach_days
SOURCE_SHARE = 0.5        # supply.regional.source_share
RESERVE_MONTHS = 1.0      # supply.regional.civil_reserve_months


def solve(supply_by_source, demand_by_sink, arcs):
    """Minimum cost flow with an unlimited dummy to balance: returns delivered units and total cost.
    arcs: (source, sink, unit cost, capacity). Names are any hashable; delivered per sink is in the third value."""
    names = {}
    def node(name):
        return names.setdefault(name, len(names))
    flow = min_cost_flow.SimpleMinCostFlow()
    SHORT = "__unmet__"
    for source, sink, cost, capacity in arcs:
        flow.add_arc_with_capacity_and_unit_cost(node(source), node(sink), int(capacity), int(cost))
    total_demand = sum(demand_by_sink.values())
    total_supply = sum(supply_by_source.values())
    # Whatever cannot be delivered comes from the dummy at a very high cost: the solver always balances.
    penalty = 10**7
    for sink, amount in demand_by_sink.items():
        flow.add_arc_with_capacity_and_unit_cost(node(SHORT), node(sink), int(amount), penalty)
    spare = "__unused__"
    for source, amount in supply_by_source.items():
        flow.add_arc_with_capacity_and_unit_cost(node(source), node(spare), int(amount), 0)
    flow.add_arc_with_capacity_and_unit_cost(node(SHORT), node(spare), int(total_demand), 0)
    for source, amount in supply_by_source.items():
        flow.set_node_supply(node(source), int(amount))
    for sink, amount in demand_by_sink.items():
        flow.set_node_supply(node(sink), -int(amount))
    flow.set_node_supply(node(SHORT), int(total_demand))
    flow.set_node_supply(node(spare), -int(total_supply))
    status = flow.solve()
    if status != flow.OPTIMAL:
        raise RuntimeError(f"no solution: {status}")
    delivered = {sink: 0 for sink in demand_by_sink}
    inverse = {v: k for k, v in names.items()}
    cost = 0
    for arc in range(flow.num_arcs()):
        tail, head, moved = inverse[flow.tail(arc)], inverse[flow.head(arc)], flow.flow(arc)
        if head in demand_by_sink and tail != SHORT:
            delivered[head] += moved
        if tail != SHORT and head != spare:
            cost += moved * flow.unit_cost(arc)
    return sum(delivered.values()), cost, delivered


def example():
    """The brief's case: 10,000 units through three roads of different capacity, cost and risk."""
    roads = [
        {"name": "strada larga", "capacity": 6000, "days": 12, "risk": 0.3, "stock": 7000},
        {"name": "strada breve", "capacity": 3000, "days": 5, "risk": 0.1, "stock": 3500},
        {"name": "valico", "capacity": 2500, "days": 9, "risk": 0.5, "stock": 4000},
    ]
    out = []
    # Risk enters as the share expected to arrive; time as the cost.
    arcs = [(r["name"], "esercito", r["days"], int(r["capacity"] * (1 - r["risk"]))) for r in roads]
    supplies = {r["name"]: int(r["stock"] * (1 - r["risk"])) for r in roads}
    delivered, cost, per = solve(supplies, {"esercito": 10000}, arcs)
    # Each road alone, as an AI with one line would use it.
    for r in roads:
        one_delivered, one_cost, _ = solve({r["name"]: int(r["stock"] * (1 - r["risk"]))}, {"esercito": 10000}, [(r["name"], "esercito", r["days"], int(r["capacity"] * (1 - r["risk"])))])
        out.append({"road": r["name"], "delivered": one_delivered, "cost": one_cost})
    return {"asked": 10000, "best_delivered": delivered, "best_cost": cost, "days_per_unit": round(cost / max(1, delivered), 2), "each_road_alone": out}


def compare_snapshot(graph, snapshot):
    provinces = holder_map(snapshot)
    columns = {name: i for i, name in enumerate(snapshot["armies_columns"])}
    armies = []
    for army in snapshot["armies"]:
        tag, where, men = army[columns["owner"]], army[columns["province"]], army[columns["men"]]
        if where not in graph or where not in provinces or men <= 0 or army[columns["supply"]] >= 1000 or not enemies_of(snapshot, tag):
            continue
        armies.append({"id": army[columns["id"]], "tag": tag, "province": where, "men": men, "supply": army[columns["supply"]]})
    if not armies:
        return None
    available = {p: int(max(0, x["stock"] - x["people"] * RESERVE_MONTHS) * SOURCE_SHARE) for p, x in provinces.items()}
    near_all = {}
    for a in armies:
        lengths = nx.single_source_dijkstra_path_length(graph, a["province"], cutoff=REACH_DAYS, weight="days")
        near_all[a["id"]] = lengths
    def run(market_limit):
        demand = {f"army:{a['id']}": RATION_PER_1000 * a["men"] // 1000 for a in armies}
        arcs, supplies = [], {}
        for a in armies:
            enemies = enemies_of(snapshot, a["tag"])
            market = provinces[a["province"]]["market"]
            for p, days in near_all[a["id"]].items():
                x = provinces.get(p)
                if not x or available.get(p, 0) <= 0:
                    continue
                if x["holder"] != a["tag"] and x["holder"] not in enemies:
                    continue
                if market_limit and x["market"] != market:
                    continue
                supplies[p] = available[p]
                arcs.append((p, f"army:{a['id']}", int(days), available[p]))
        delivered, cost, per = solve(supplies, demand, arcs) if arcs else (0, 0, {})
        return delivered, sum(demand.values()), cost
    with_market, asked, _ = run(True)
    without_market, _, _ = run(False)
    return {"day": snapshot["day"], "armies": len(armies), "asked_t": asked / 1000, "best_same_market_t": with_market / 1000, "best_any_market_t": without_market / 1000}


def report(graph_path, report_path):
    _, graph = load_graph(graph_path)
    source = json.loads(pathlib.Path(report_path).read_text(encoding="utf-8"))
    rows = [r for r in (compare_snapshot(graph, s) for s in source["snapshots"]) if r]
    asked = sum(r["asked_t"] for r in rows)
    same = sum(r["best_same_market_t"] for r in rows)
    free = sum(r["best_any_market_t"] for r in rows)
    # What the engine really gave, at the close of those same runs, by category of the report.
    cells = source["cells"]
    outside = [c for k, c in cells.items() if not k.startswith(("national|", "allied|"))]
    need = sum(c["need"] for c in outside)
    regional = sum(c["regional"] for c in outside)
    return {"seed": source["seed"], "snapshots_with_hungry_armies": len(rows), "asked_t": round(asked), "best_same_market_t": round(same), "best_any_market_t": round(free), "share_same_market": round(same / max(1, asked), 3), "share_any_market": round(free / max(1, asked), 3), "engine_regional_share_of_need": round(regional / max(1, need), 3)}


def main():
    if "--example" in sys.argv:
        print(json.dumps(example(), indent=1, ensure_ascii=False))
        return
    result = report(sys.argv[1], sys.argv[2])
    if "--json" in sys.argv:
        pathlib.Path(sys.argv[sys.argv.index("--json") + 1]).write_text(json.dumps(result, indent=1), encoding="utf-8")
    print(json.dumps(result, indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main()
