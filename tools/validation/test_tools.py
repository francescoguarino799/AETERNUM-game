#!/usr/bin/env python3
"""The validation tools against worlds small enough to check by hand. python -m unittest test_tools (from this folder)."""
import json
import pathlib
import sys as _sys
_sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # an embedded Python does not add it
import tempfile
import unittest

import networkx as nx

import logistics_network as ln
import supply_flow as sf


def province(pid, owner, controller="", development=5, stock=0, produced=0, people=0, market="m"):
    return [pid, owner, controller, development, stock, produced, people, market]


def snapshot(provinces, armies, wars=(), bonds=()):
    return {"day": 100, "provinces_columns": ["id", "owner", "controller", "development", "grain_stock", "grain_produced", "grain_people", "market"], "provinces": provinces, "armies_columns": ["id", "owner", "province", "men", "supply", "provisions", "destination"], "armies": armies, "wars": [list(w) for w in wars], "bonds": [list(b) for b in bonds]}


def chain(*names):
    graph = nx.Graph()
    for a, b in zip(names, names[1:]):
        graph.add_edge(a, b, days=3, km=60)
    return graph


class Reading(unittest.TestCase):
    def test_graph_and_engine_paths_are_read_as_written(self):
        data = {"nodes": [["a", 0, 0], ["b", 1, 0], ["c", 2, 0], ["z", 9, 9]], "edges": [["a", "b", 3, 60], ["b", "c", 4, 80]], "engine_paths": [["a", "c", True, 7], ["a", "z", False, -1]]}
        with tempfile.TemporaryDirectory() as folder:
            path = pathlib.Path(folder) / "g.json"
            path.write_text(json.dumps(data), encoding="utf-8")
            loaded, graph = ln.load_graph(path)
        self.assertEqual(graph.number_of_nodes(), 4)
        self.assertEqual(graph["a"]["b"]["days"], 3)
        self.assertEqual(ln.check_engine_paths(loaded, graph), (2, 0, []))

    def test_a_different_distance_is_reported_not_hidden(self):
        data = {"engine_paths": [["a", "c", True, 99]]}
        same, different, examples = ln.check_engine_paths(data, chain("a", "b", "c"))
        self.assertEqual((same, different), (0, 1))
        self.assertEqual(examples[0][3], 99)

    def test_provinces_are_read_with_their_holder(self):
        places = ln.holder_map(snapshot([province("a", "AAA"), province("b", "AAA", "BBB")], []))
        self.assertEqual(places["a"]["holder"], "AAA")
        self.assertEqual(places["b"]["holder"], "BBB")


class Lines(unittest.TestCase):
    def test_an_army_cut_off_by_the_enemy_is_seen(self):
        graph = chain("home", "enemy1", "there")
        snap = snapshot([province("home", "AAA"), province("enemy1", "BBB"), province("there", "BBB", "AAA")], [[1, "AAA", "there", 3000, 200, 0, ""]], wars=[("AAA", "BBB")])
        rows = ln.analyse_snapshot(graph, snap)
        self.assertEqual(rows[0]["line"], "cut_off")

    def test_a_single_province_of_connection_is_seen(self):
        graph = chain("home", "held", "there")
        snap = snapshot([province("home", "AAA"), province("held", "BBB", "AAA"), province("there", "BBB", "AAA")], [[1, "AAA", "there", 3000, 200, 0, ""]], wars=[("AAA", "BBB")])
        rows = ln.analyse_snapshot(graph, snap)
        self.assertEqual(rows[0]["line"], "connected")
        self.assertEqual(rows[0]["single_points"], 1)
        self.assertEqual(rows[0]["length"], 6)

    def test_two_roads_are_not_a_single_point(self):
        graph = chain("home", "n", "there")
        graph.add_edge("home", "s", days=3, km=60)
        graph.add_edge("s", "there", days=3, km=60)
        snap = snapshot([province("home", "AAA"), province("n", "BBB", "AAA"), province("s", "BBB", "AAA"), province("there", "BBB", "AAA")], [[1, "AAA", "there", 3000, 200, 0, ""]], wars=[("AAA", "BBB")])
        self.assertEqual(ln.analyse_snapshot(graph, snap)[0]["single_points"], 2)

    def test_equal_provinces_come_in_a_fixed_order(self):
        graph = chain("a", "b", "c", "d", "e")
        snap = snapshot([province(x, "AAA") for x in "abcde"], [])
        self.assertEqual(ln.split_provinces(graph, snap)[0]["examples"], ["b", "c", "d"])

    def test_a_province_that_splits_a_state_is_found(self):
        graph = chain("a", "b", "c")
        snap = snapshot([province("a", "AAA"), province("b", "AAA", development=9), province("c", "AAA")], [])
        states = ln.split_provinces(graph, snap)
        self.assertEqual(states[0]["examples"], ["b"])

    def test_an_army_at_home_is_no_concern_of_this(self):
        snap = snapshot([province("a", "AAA")], [[1, "AAA", "a", 3000, 1000, 0, ""]])
        graph = nx.Graph()
        graph.add_node("a")
        self.assertEqual(ln.analyse_snapshot(graph, snap), [])


class Flows(unittest.TestCase):
    def test_the_cheapest_road_is_filled_first_and_capacity_holds(self):
        delivered, cost, per = sf.solve({"x": 100, "y": 100}, {"army": 120}, [("x", "army", 1, 50), ("y", "army", 5, 100)])
        self.assertEqual(delivered, 120)
        self.assertEqual(cost, 50 * 1 + 70 * 5)
        self.assertEqual(per["army"], 120)

    def test_what_cannot_arrive_does_not_arrive(self):
        delivered, _, _ = sf.solve({"x": 30}, {"army": 100}, [("x", "army", 1, 100)])
        self.assertEqual(delivered, 30)

    def test_the_example_needs_more_than_one_road(self):
        out = sf.example()
        self.assertEqual(out["asked"], 10000)
        alone = max(r["delivered"] for r in out["each_road_alone"])
        self.assertGreater(out["best_delivered"], alone)
        self.assertLessEqual(out["best_delivered"], out["asked"])

    def test_a_market_limit_can_only_cost_grain(self):
        graph = chain("there", "same", "other")
        snap = snapshot([province("there", "BBB", "AAA", market="m1"), province("same", "BBB", stock=20000, market="m1"), province("other", "BBB", stock=2000000, market="m2")], [[1, "AAA", "there", 5000, 100, 0, ""]], wars=[("AAA", "BBB")])
        row = sf.compare_snapshot(graph, snap)
        self.assertEqual(row["asked_t"], 50)
        self.assertEqual(row["best_same_market_t"], 10)
        self.assertEqual(row["best_any_market_t"], 50)


class Repeatable(unittest.TestCase):
    def test_the_same_world_gives_the_same_answer(self):
        graph = chain("home", "held", "there")
        snap = snapshot([province("home", "AAA"), province("held", "BBB", "AAA"), province("there", "BBB", "AAA", stock=9000)], [[1, "AAA", "there", 3000, 200, 0, ""]], wars=[("AAA", "BBB")])
        self.assertEqual(ln.analyse_snapshot(graph, snap), ln.analyse_snapshot(graph, snap))
        self.assertEqual(sf.compare_snapshot(graph, snap), sf.compare_snapshot(graph, snap))
        self.assertEqual(sf.example(), sf.example())


if __name__ == "__main__":
    unittest.main()
