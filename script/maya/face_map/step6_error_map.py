"""step6: 误差分布扫描 (按通道 x 区域)

读取 map_dna.json + 探针数据, 用存储的系数重算, 输出各通道在各区域的最大误差。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import json

import numpy as np

from config import regions, WORK

MESH_KEYS = ["head", "eyeL", "eyeR"]


def main():
    pf = json.load(open(WORK / "probe4_verts.json", encoding="utf-8"))
    pg = json.load(open(WORK / "G4_verts.json", encoding="utf-8"))
    mapd = json.load(open(WORK / "map_dna.json", encoding="utf-8"))

    fb = np.concatenate([np.asarray(pf["base"][k]) for k in MESH_KEYS])
    fc = np.asarray([np.concatenate([np.asarray(c[k]) for k in MESH_KEYS]) for c in pf["columns"]])
    gb = np.concatenate([np.asarray(pg["base"][k]) for k in MESH_KEYS])

    n_head = len(np.asarray(pf["base"]["head"])) // 3
    nh3 = n_head * 3
    P = fb[:nh3].reshape(-1, 3)
    x, y, z = P[:, 0], P[:, 1], P[:, 2]
    masks = {k: f(x, y, z) for k, f in regions().items()}

    G = {}
    for s in pg["samples"]:
        key = (s["ctrl"], s["attr"])
        if key not in G or abs(s["value"]) > abs(G[key][0]):
            t = np.concatenate([np.asarray(s["verts"][k]) for k in MESH_KEYS]) - gb
            G[key] = (float(s["value"]), t)

    dd = (fc - fb[None, :]).T
    rows = []
    for name, v in mapd["channels"].items():
        key = tuple(name.split(".", 1))
        if key not in G:
            continue
        _, t = G[key]
        pred = dd @ (np.array(v["coef"]) * v["ref_value"])
        tv = t[:nh3].reshape(-1, 3)
        pv = pred[:nh3].reshape(-1, 3)

        cells = {}
        for rn, m in masks.items():
            cells[rn] = float(np.linalg.norm((pv - tv)[m], axis=1).max()) if m.sum() else float("nan")
        worst_r = max(cells, key=lambda k: cells[k])
        rows.append((name, cells, cells[worst_r], worst_r))

    rows.sort(key=lambda r: -r[2])

    print("%-28s %s" % ("通道", " ".join("%7s" % k for k in masks)))
    print("-" * (28 + 8 * len(masks)))
    for name, cells, _, _ in rows:
        print("%-28s %s" % (name, " ".join("%7.2f" % cells[k] if not np.isnan(cells[k]) else "      -" for k in masks)))

    print("\n=== 误差最大的 8 个通道 ===")
    for name, cells, w, wr in rows[:8]:
        print("  %-28s %.2f 在 %s" % (name, w, wr))

    print("\n=== 各区域统计 ===")
    print("%-8s %10s %10s" % ("区域", "平均", "最大"))
    for rn in masks:
        vals = [r[1][rn] for r in rows if not np.isnan(r[1][rn])]
        if vals:
            print("%-8s %10.3f %10.3f" % (rn, np.mean(vals), np.max(vals)))


if __name__ == "__main__":
    main()
