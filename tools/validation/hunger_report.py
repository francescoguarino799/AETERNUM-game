#!/usr/bin/env python3
"""Where armies go hungry, from `aeternum_sim run --logistics-report FILE`, and what changed between two configurations.

    python hunger_report.py DIR BASE,NEW [--md OUT.md]

DIR holds l_<config>_<seed>.json. The change is split by shift-share, exact by construction, for each kind of place:
    exposure effect = (new men-days - old men-days) x mean rate
    rate effect     = (new rate - old rate) x mean men-days
Only seeds present for both configurations are compared. Standard library only.
"""
import json
import pathlib
import re
import sys
from collections import defaultdict

GROUPS = {
    "A. Terra nemica o conquistata, fermi": lambda t, a: t in ("enemy", "conquered") and a in ("stationary", "occupying"),
    "B. In marcia fuori dalle proprie linee": lambda t, a: t in ("enemy", "conquered", "neutral", "stateless") and a == "march",
    "C. Assedio": lambda t, a: a == "siege",
    "Altro: ritirata, quartieri, neutrali": lambda t, a: True,
}


def group_of(cell):
    territory, activity = cell.split("|")
    for name, test in GROUPS.items():
        if test(territory, activity):
            return name
    raise AssertionError(cell)


def load(directory, config):
    out = {}
    for path in sorted(pathlib.Path(directory).glob(f"l_{config}_*.json")):
        seed = re.search(r"_(\d+)\.json$", path.name).group(1)
        out[seed] = json.loads(path.read_text(encoding="utf-8"))
    return out


def summed(runs, seeds):
    cells = defaultdict(lambda: defaultdict(int))
    for seed in seeds:
        for key, cell in runs[seed]["cells"].items():
            for field, value in cell.items():
                cells[key][field] += value
    return cells


def table(rows, head):
    lines = ["| " + " | ".join(head) + " |", "|---|" + "---:|" * (len(head) - 1)]
    lines += ["| " + " | ".join(str(x) for x in row) + " |" for row in rows]
    return lines


def rate(lost, men_days):
    return 1000 * lost / men_days if men_days else 0.0


def main():
    directory, configs = sys.argv[1], sys.argv[2].split(",")
    base_name, new_name = configs[0], configs[-1]
    base, new = load(directory, base_name), load(directory, new_name)
    seeds = sorted(set(base) & set(new), key=int)
    if not seeds:
        sys.exit("no seed in common")
    n = len(seeds)
    a, b = summed(base, seeds), summed(new, seeds)
    out = [f"Confronto {base_name} → {new_name}, stessi seed ({n}): {', '.join(seeds)}. Valori medi per corsa.", ""]

    # --- does the ledger agree? -------------------------------------------------------------------
    disagree = [(c, s) for c, runs in ((base_name, base), (new_name, new)) for s in seeds if runs[s]["hunger_in_cells"] != runs[s]["hunger_in_ledger"]]
    out += [f"Fame contata nelle celle contro registro delle perdite: {'identica in tutte le corse' if not disagree else 'DIVERSA: ' + str(disagree)}.", ""]

    # --- every cell -----------------------------------------------------------------------------------
    rows = []
    for key in sorted(set(a) | set(b), key=lambda k: -b[k]["lost_hunger"]):
        x, y = a[key], b[key]
        short = 100 * y["army_months_short"] / y["army_months"] if y["army_months"] else 0
        met = 100 * y["supply_men"] / (1000 * y["men_at_close"]) if y["men_at_close"] else 0
        rows.append([key, round(x["men_days"] / n / 1e6, 1), round(y["men_days"] / n / 1e6, 1), round(x["lost_hunger"] / n), round(y["lost_hunger"] / n), f"{rate(x['lost_hunger'], x['men_days']):.2f}", f"{rate(y['lost_hunger'], y['men_days']):.2f}", f"{short:.0f}%", f"{met:.0f}%"])
    out += ["## Ogni categoria", ""] + table(rows, ["territorio|attività", f"M uomini-giorno {base_name}", f"M uomini-giorno {new_name}", f"fame {base_name}", f"fame {new_name}", f"per 1000 u-g {base_name}", f"per 1000 u-g {new_name}", "mesi a corto", "rifornimento medio"]) + [""]

    # --- what was asked and found -------------------------------------------------------------------
    rows = []
    for key in sorted(b, key=lambda k: -b[k]["need"]):
        y = b[key]
        if not y["need"]:
            continue
        t = y["need"]
        rows.append([key, round(t / 1000 / n), f"{100 * y['local'] / t:.0f}%", f"{100 * y['regional'] / t:.0f}%", f"{100 * y['carried'] / t:.0f}%", f"{100 * max(0, t - y['local'] - y['regional'] - y['carried']) / t:.0f}%"])
    out += ["## Grano chiesto e trovato (" + new_name + ")", ""] + table(rows, ["categoria", "tonnellate chieste", "sul posto", "dal mercato", "trasportato", "mancante"]) + [""]

    # --- shift-share ----------------------------------------------------------------------------------
    groups = defaultdict(lambda: [0, 0, 0, 0])
    for key in set(a) | set(b):
        g = groups[group_of(key)]
        g[0] += a[key]["men_days"]
        g[1] += b[key]["men_days"]
        g[2] += a[key]["lost_hunger"]
        g[3] += b[key]["lost_hunger"]
    rows, total, exposure_total, rate_total = [], 0, 0, 0
    for name in GROUPS:
        e0, e1, l0, l1 = groups[name]
        r0, r1 = rate(l0, e0), rate(l1, e1)
        exposure = (e1 - e0) * (r0 + r1) / 2 / 1000
        change = (r1 - r0) * (e0 + e1) / 2 / 1000
        total += l1 - l0
        exposure_total += exposure
        rate_total += change
        rows.append([name, round(l0 / n), round(l1 / n), f"{r0:.2f}", f"{r1:.2f}", round(exposure / n), round(change / n), round((l1 - l0) / n)])
    rows.append(["Totale", round(sum(g[2] for g in groups.values()) / n), round(sum(g[3] for g in groups.values()) / n), "", "", round(exposure_total / n), round(rate_total / n), round(total / n)])
    out += ["## Scomposizione dell'aumento", ""] + table(rows, ["gruppo", f"fame {base_name}", f"fame {new_name}", "tasso prima", "tasso dopo", "effetto esposizione", "effetto tasso", "variazione"]) + [""]
    if abs(total) * 20 < sum(g[2] for g in groups.values()):
        out.append(f"La variazione totale è sotto il 5%: esposizione {round(exposure_total / n)} e tasso {round(rate_total / n)} per corsa si compensano.")
    else:
        out.append(f"Della variazione totale, {100 * exposure_total / total:.0f}% viene da più tempo esposto e {100 * rate_total / total:.0f}% da un tasso diverso.")

    # --- short months: what kind of province, what size of army -------------------------------------------
    columns = new[seeds[0]]["short_columns"]
    index = {c: i for i, c in enumerate(columns)}
    rows_short = [r for s in seeds for r in new[s]["short"]]
    bucket = defaultdict(lambda: [0, 0, 0])
    for r in rows_short:
        size = "fino a 3000" if r[index["men"]] <= 3000 else "3001-8000" if r[index["men"]] <= 8000 else "8001-20000" if r[index["men"]] <= 20000 else "oltre 20000"
        bucket[size][0] += 1
        bucket[size][1] += r[index["men"]]
        bucket[size][2] += r[index["loss"]]
    out += ["", "## Mesi a corto di grano per dimensione dell'esercito (" + new_name + ")", ""]
    out += table([[k, round(v[0] / n, 1), round(v[1] / max(1, v[0])), round(v[2] / n), f"{100 * v[2] / max(1, v[1]):.2f}%"] for k, v in sorted(bucket.items())], ["uomini", "mesi per corsa", "uomini medi", "perdite per corsa", "perdita mensile"])

    text = "\n".join(out) + "\n"
    if "--md" in sys.argv:
        pathlib.Path(sys.argv[sys.argv.index("--md") + 1]).write_text(text, encoding="utf-8")
    sys.stdout.buffer.write(text.encode("utf-8"))


if __name__ == "__main__":
    main()
