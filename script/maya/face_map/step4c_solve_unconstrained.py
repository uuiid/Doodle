"""step4c: GUI 版求解, 带尺度归一化

GUI control 置 1 的位移远超控制器量程, 直接求解会饱和。
改为: 先求无约束最小二乘, 允许负系数, 再按需要缩放。
"""
import argparse
import collections
import json
import sys

sys.path.insert(0, r"E:\Doodle\script\maya\face_map")

import numpy as np

from config import INNER_LIP_WEIGHT, WORK
from step4_solve import CHANNEL_ORDER, MESH_KEYS

MESH_KEYS_3 = ["head", "eyeL", "eyeR"]
MAX_COEF = 2.0


def log(m):
    print("[4c] " + m, flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--inner-weight", type=float, default=INNER_LIP_WEIGHT)
    ap.add_argument("--ridge", type=float, default=1e-6)
    args = ap.parse_args()

    pf = json.load(open(WORK / "probe_gui_verts.json", encoding="utf-8"))
    pg = json.load(open(WORK / "G4_verts.json", encoding="utf-8"))

    fb = np.concatenate([np.asarray(pf["base"][k]) for k in MESH_KEYS])
    fc = np.asarray([np.concatenate([np.asarray(c[k]) for k in MESH_KEYS]) for c in pf["columns"]])
    gb = np.concatenate([np.asarray(pg["base"][k]) for k in MESH_KEYS])

    n_head = len(np.asarray(pf["base"]["head"])) // 3
    P = fb[: n_head * 3].reshape(-1, 3)
    nv = len(P)

    D = (fc - fb[None, :]).T
    n_in = fc.shape[0]
    valid = np.where(np.linalg.norm(D, axis=0) > 1e-6)[0]
    Dv = D[:, valid]
    log("有效基 %d / %d" % (len(valid), n_in))

    x_, y_, z_ = P[:, 0], P[:, 1], P[:, 2]
    mouth = (np.abs(x_) < 4) & (y_ > 162) & (y_ < 170)
    inner = mouth & (z_ >= 1.0) & (z_ < 4.5)

    W = np.ones(len(fb))
    wh = np.ones(nv)
    wh[inner] = args.inner_weight
    W[: n_head * 3] = np.repeat(wh, 3)
    Dw = Dv * W[:, None]

    G = collections.defaultdict(list)
    for s in pg["samples"]:
        t = np.concatenate([np.asarray(s["verts"][k]) for k in MESH_KEYS]) - gb
        if np.linalg.norm(t) < 1e-9:
            continue
        G[(s["ctrl"], s["attr"])].append((float(s["value"]), t))

    A = Dw.T @ Dw
    A += args.ridge * np.trace(A) / Dv.shape[1] * np.eye(Dv.shape[1])
    Atinv_Dt = np.linalg.solve(A, Dw.T)

    result = {}
    errs = []
    scales = []
    for name in CHANNEL_ORDER:
        key = tuple(name.split(".", 1))
        if key not in G:
            log("跳过 %s" % name)
            continue
        v, t = sorted(G[key], key=lambda p: -abs(p[0]))[0]
        tw = t * W

        best = None
        for lam in (1e-6, 1e-5, 1e-4, 1e-3, 1e-2, 1e-1, 1.0):
            Ai = Dw.T @ Dw + lam * np.trace(Dw.T @ Dw) / Dv.shape[1] * np.eye(Dv.shape[1])
            x = np.linalg.solve(Ai, Dw.T @ tw)
            e = float(np.linalg.norm(Dv @ x - t) / (np.linalg.norm(t) + 1e-12))
            mx = float(np.abs(x).max()) if x.size else 0.0
            if mx <= MAX_COEF and mx > 0:
                best = x
                break
        if best is None:
            Ai = Dw.T @ Dw + 1.0 * np.trace(Dw.T @ Dw) / Dv.shape[1] * np.eye(Dv.shape[1])
            best = np.linalg.solve(Ai, Dw.T @ tw)

        x = best
        e = float(np.linalg.norm(Dv @ x - t) / (np.linalg.norm(t) + 1e-12))
        errs.append(e)

        full = np.zeros(n_in)
        for j, vi in enumerate(valid):
            full[vi] = x[j] / v
        scales.append(np.abs(full).max())
        result[name] = {"coef": full.tolist(), "ref_value": float(v), "rel_err": e}

    log("无约束误差 平均 %.4f 最大 %.4f" % (np.mean(errs), np.max(errs)))
    log("系数绝对值最大值 中位 %.3f 最大 %.3f" % (np.median(scales), np.max(scales)))

    out = WORK / "map_dna_gui.json"
    with open(out, "w", encoding="utf-8") as f:
        json.dump({
            "input_count": n_in,
            "valid_inputs": [int(q) for q in valid],
            "inner_lip_weight": args.inner_weight,
            "solver": "unconstrained",
            "channels": result,
        }, f, ensure_ascii=False, indent=1)
    log("写入 %s" % out)


if __name__ == "__main__":
    main()
