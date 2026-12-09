"""step4: A+B 串联求解 G 控制器 -> DNA 输入的映射系数

A: 无约束最小二乘给初值
B: [0,1] 边界约束求解 (coord: 坐标下降 / qp: scipy lsq_linear)

用法:
  python step4_solve.py              默认 coord
  python step4_solve.py --solver qp  用 QP
输出: map_dna.json
"""
import argparse
import collections
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np

from config import INNER_LIP_WEIGHT, RIDGE, WORK

CHANNEL_ORDER = [
    "ctrlBrow_L.outerUpDown", "ctrlBrow_L.squeeze", "ctrlBrow_R.outerUpDown", "ctrlBrow_R.squeeze",
    "ctrlCheek_L.translateX", "ctrlCheek_L.translateY", "ctrlCheek_R.translateX", "ctrlCheek_R.translateY",
    "ctrlEye_L.blink", "ctrlEye_L.squint", "ctrlEye_R.blink", "ctrlEye_R.squint",
    "ctrlMouth_M.jawForward", "ctrlMouth_M.jawSide", "ctrlMouth_M.lipSide",
    "ctrlMouth_M.lowerPress", "ctrlMouth_M.lowerPucker", "ctrlMouth_M.lowerRoll", "ctrlMouth_M.lowerSqueeze",
    "ctrlMouth_M.upperPress", "ctrlMouth_M.upperPucker", "ctrlMouth_M.upperRoll", "ctrlMouth_M.upperSqueeze",
    "ctrlNose_L.translateX", "ctrlNose_L.translateY", "ctrlNose_R.translateX", "ctrlNose_R.translateY",
    "ctrlEmotions_M.angry", "ctrlEmotions_M.contempt", "ctrlEmotions_M.disgust", "ctrlEmotions_M.fear",
    "ctrlEmotions_M.happy", "ctrlEmotions_M.sad", "ctrlEmotions_M.surprise",
    "ctrlPhonemes_M.aaa", "ctrlPhonemes_M.ahh", "ctrlPhonemes_M.eh", "ctrlPhonemes_M.fff",
    "ctrlPhonemes_M.gk", "ctrlPhonemes_M.iee", "ctrlPhonemes_M.lntd", "ctrlPhonemes_M.mbp",
    "ctrlPhonemes_M.ohh", "ctrlPhonemes_M.rrr", "ctrlPhonemes_M.schwa", "ctrlPhonemes_M.ssh",
    "ctrlPhonemes_M.sss", "ctrlPhonemes_M.tth", "ctrlPhonemes_M.uuu", "ctrlPhonemes_M.www",
]

MESH_KEYS = ["head", "eyeL", "eyeR"]


def log(m):
    print("[step4] " + m, flush=True)


def coord_descent(A, b, x0, iters=80):
    dg = np.diag(A).copy()
    dg[dg < 1e-12] = 1e-12
    x = np.clip(x0, 0.0, 1.0).copy()
    for _ in range(iters):
        mx = 0.0
        for j in range(len(x)):
            r = b[j] - (A[j] @ x) + A[j, j] * x[j]
            xj = np.clip(r / dg[j], 0.0, 1.0)
            mx = max(mx, abs(xj - x[j]))
            x[j] = xj
        if mx < 1e-12:
            break
    return x


def solve_qp(Dw, tw):
    from scipy.optimize import lsq_linear

    return lsq_linear(Dw, tw, bounds=(0.0, 1.0), method="trf", tol=1e-10, max_iter=800).x


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--solver", choices=["coord", "qp"], default="coord")
    ap.add_argument("--inner-weight", type=float, default=INNER_LIP_WEIGHT)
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
    log("唇内侧 %d 顶点, 权重 %.1f" % (inner.sum(), args.inner_weight))

    G = collections.defaultdict(list)
    for s in pg["samples"]:
        t = np.concatenate([np.asarray(s["verts"][k]) for k in MESH_KEYS]) - gb
        if np.linalg.norm(t) < 1e-9:
            continue
        G[(s["ctrl"], s["attr"])].append((float(s["value"]), t))

    A = Dw.T @ Dw
    A += RIDGE * np.trace(A) / Dv.shape[1] * np.eye(Dv.shape[1])

    result = {}
    errs = []
    for i, name in enumerate(CHANNEL_ORDER):
        key = tuple(name.split(".", 1))
        if key not in G:
            log("跳过 %s (无采样)" % name)
            continue
        pts = sorted(G[key], key=lambda p: -abs(p[0]))
        v, t = pts[0]
        tw = t * W

        if args.solver == "qp":
            x = solve_qp(Dw, tw)
        else:
            sol = np.linalg.solve(A, Dw.T @ tw)
            hi = float(sol.max())
            s0 = min(1.0, 1.0 / hi) if hi > 1.0 else 1.0
            x = coord_descent(A, Dw.T @ tw, sol * s0)

        e = float(np.linalg.norm(Dv @ x - t) / (np.linalg.norm(t) + 1e-12))
        errs.append(e)

        full = np.zeros(n_in)
        for j, vi in enumerate(valid):
            full[vi] = x[j] / v
        result[name] = {"coef": full.tolist(), "ref_value": float(v), "rel_err": e}

        if (i + 1) % 10 == 0:
            log("%d/%d" % (i + 1, len(CHANNEL_ORDER)))

    log("拟合误差 平均 %.4f 最大 %.4f" % (np.mean(errs), np.max(errs)))

    out = WORK / "map_dna_gui.json"
    with open(out, "w", encoding="utf-8") as f:
        json.dump({
            "input_count": n_in,
            "valid_inputs": [int(q) for q in valid],
            "inner_lip_weight": args.inner_weight,
            "solver": args.solver,
            "channels": result,
        }, f, ensure_ascii=False, indent=1)
    log("写入 %s" % out)


if __name__ == "__main__":
    main()
