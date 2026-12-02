#!/usr/bin/env python3
"""The supply lines of AETERNUM read with NetworkX. It observes exports of the simulation and decides nothing.

    python logistics_network.py GRAPH.json REPORT.json [--md OUT.md] [--json OUT.json]

GRAPH.json:  aeternum_sim run --logistics-graph FILE   (the engine's land graph and some of its own shortest paths)
REPORT.json: aeternum_sim run --logistics-report FILE --logistics-snapshots   (the world once a year)

It checks that the graph it reads gives the engine's own distances, then, for every army outside its lands in each snapshot:
- does a chain of friendly land connect it to its own territory (otherwise: cut off);
- how many provinces of that chain, if lost, would cut it (single points of failure);
- whether a siege hangs on such a line.
And for the map: bridges, articulation points, and provinces whose loss would split a state's territory.
"""
import json
import pathlib
import sys
from collections import Counter

import networkx as nx


def load_graph(path):
    data = json.loads(pathlib.Path(path).read_text(encoding="utf-8"))
    graph = nx.Graph()
    for node in data["nodes"]:
        graph.add_node(node[0], lon=node[1], lat=node[2])
    for a, b, days, km in data["edges"]:
        graph.add_edge(a, b, days=max(1, days), km=km)
    return data, graph


def check_engine_paths(data, graph):
    """The same shortest paths as the engine, or this analysis is not about the same world."""
    same = different = 0
    examples = []
    for a, b, found, days in data["engine_paths"]:
        reachable = nx.has_path(graph, a, b)
        mine = nx.shortest_path_length(graph, a, b, weight="days") if reachable else -1
        if reachable == found and (not found or mine == days):
            same += 1
        else:
            different += 1
            if len(examples) < 5:
                examples.append((a, b, found, days, mine))
    return same, different, examples


def holder_map(snapshot):
    columns = {name: i for i, name in enumerate(snapshot["provinces_columns"])}
    out = {}
    for row in snapshot["provinces"]:
        controller = row[columns["controller"]]
        out[row[columns["id"]]] = {"owner": row[columns["owner"]], "holder": controller or row[columns["owner"]], "development": row[columns["development"]], "stock": row[columns["grain_stock"]], "produced": row[columns["grain_produced"]], "people": row[columns["grain_people"]], "market": row[columns["market"]]}
    return out


def friends_of(snapshot, tag):
    bound = {tag}
    for kind, a, b in snapshot["bonds"]:
        if a == tag:
            bound.add(b)
        elif b == tag:
            bound.add(a)
    return bound


def enemies_of(snapshot, tag):
    return {b if a == tag else a for a, b in snapshot["wars"] if tag in (a, b)}


def analyse_snapshot(graph, snapshot):
    provinces = holder_map(snapshot)
    columns = {name: i for i, name in enumerate(snapshot["armies_columns"])}
    rows = []
    for army in snapshot["armies"]:
        tag, where, men = army[columns["owner"]], army[columns["province"]], army[columns["men"]]
        supply = army[columns["supply"]]
        if where not in graph or where not in provinces:
            continue
        place = provinces[where]
        if place["owner"] == tag and place["holder"] == tag:
            continue
        friends = friends_of(snapshot, tag)
        if place["holder"] in friends and place["owner"] in friends:
            continue
        # The line: its own lands, through land held by it or by a friend, to where it stands.
        allowed = {p for p, x in provinces.items() if x["holder"] in friends and p in graph} | {where}
        sub = graph.subgraph(allowed)
        home = [p for p in sub.nodes if provinces[p]["owner"] == tag and provinces[p]["holder"] == tag]
        row = {"day": snapshot["day"], "tag": tag, "province": where, "men": men, "supply": supply, "at_war": bool(enemies_of(snapshot, tag)), "besieging": False}
        component = nx.node_connected_component(sub, where)
        reachable_home = [p for p in home if p in component]
        if not reachable_home:
            row.update(line="cut_off", length=None, single_points=None)
            rows.append(row)
            continue
        lengths = nx.single_source_dijkstra_path_length(sub, where, weight="days")
        nearest = min(reachable_home, key=lambda p: (lengths.get(p, 10**9), p))
        path = nx.shortest_path(sub, where, nearest, weight="days")
        # How many provinces of the chain must fall to separate it from home: 1 is a single point of failure. Home is one
        # thing here: its own lands cannot be the province that is lost.
        single = 0
        homes = set(reachable_home)
        if where not in homes and not any(graph.has_edge(where, p) for p in homes):
            helper = sub.subgraph(component - homes).copy()
            helper.add_node("__home__")
            for p in list(helper.nodes):
                if p != "__home__" and any(sub.has_edge(p, h) for h in homes):
                    helper.add_edge(p, "__home__")
            single = len(nx.minimum_node_cut(helper, where, "__home__"))
        row.update(line="connected", length=lengths[nearest], hops=len(path) - 1, single_points=single, path_is_single=single == 1)
        rows.append(row)
    return rows


def split_provinces(graph, snapshot, top=5):
    """Provinces whose loss would split a state's own territory in two, for the largest states."""
    provinces = holder_map(snapshot)
    by_owner = Counter(x["owner"] for x in provinces.values() if x["owner"])
    out = []
    for tag, _ in by_owner.most_common(top):
        own = graph.subgraph(p for p, x in provinces.items() if x["owner"] == tag and p in graph)
        cuts = list(nx.articulation_points(own))
        out.append({"tag": tag, "provinces": own.number_of_nodes(), "parts": nx.number_connected_components(own), "articulation": len(cuts), "examples": sorted(cuts, key=lambda p: (-provinces[p]["development"], p))[:5]})
    return out


def report(graph_path, report_path):
    data, graph = load_graph(graph_path)
    same, different, examples = check_engine_paths(data, graph)
    source = json.loads(pathlib.Path(report_path).read_text(encoding="utf-8"))
    snapshots = source["snapshots"]
    rows = [row for snapshot in snapshots for row in analyse_snapshot(graph, snapshot)]
    bridges = list(nx.bridges(graph))
    articulation = list(nx.articulation_points(graph))
    components = sorted((len(c) for c in nx.connected_components(graph)), reverse=True)
    connected = [r for r in rows if r["line"] == "connected"]
    return {
        "networkx": nx.__version__,
        "seed": source["seed"],
        "snapshots": len(snapshots),
        "graph": {"nodes": graph.number_of_nodes(), "edges": graph.number_of_edges(), "components": len(components), "largest": components[:5], "isolated": sum(1 for c in components if c == 1), "bridges": len(bridges), "articulation": len(articulation)},
        "engine_paths": {"same": same, "different": different, "examples": examples},
        "armies_outside": len(rows),
        "cut_off": sum(1 for r in rows if r["line"] == "cut_off"),
        "connected": len(connected),
        "one_province_from_cut": sum(1 for r in connected if r["single_points"] == 1),
        "mean_supply_cut_off": round(sum(r["supply"] for r in rows if r["line"] == "cut_off") / max(1, sum(1 for r in rows if r["line"] == "cut_off"))),
        "mean_supply_connected": round(sum(r["supply"] for r in connected) / max(1, len(connected))),
        "mean_days_to_home": round(sum(r["length"] for r in connected) / max(1, len(connected)), 1),
        "states": split_provinces(graph, snapshots[-1]) if snapshots else [],
    }


def main():
    result = report(sys.argv[1], sys.argv[2])
    if "--json" in sys.argv:
        pathlib.Path(sys.argv[sys.argv.index("--json") + 1]).write_text(json.dumps(result, indent=1), encoding="utf-8")
    sys.stdout.buffer.write((json.dumps(result, indent=1, ensure_ascii=False) + "\n").encode("utf-8"))


if __name__ == "__main__":
    main()
