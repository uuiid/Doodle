"""step4: 求解 G 控制器 -> DNA GUI 的映射系数(正负分离)

控制器是双向的, 而 DNA 的 GUI 值只能是 [0,1], 因此按方向拆成两套系数:
    gui[i] = clamp( Σ (pos[c][i]·max(ctrl,0) + neg[c][i]·max(-ctrl,0)), 0, 1 )

每个方向独立求 [0,1] 约束下的最小二乘:
  A: 无约束最小二乘给初值
  B: 坐标下降投影回 [0,1] (或 scipy lsq_linear)

用法:
  python step4_solve.py              默认 coord
  python step4_solve.py --solver qp  用 QP
输出: map_dna_b2.json
"""
import argparse
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np

from config import INNER_LIP_WEIGHT, MAP_JSON, MESH_KEYS, PROBE_F, PROBE_G, RIDGE


def log(m):
    print("[step4] " + m, flush=True)


def coord_descent(A, b, x0, iters=400):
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
        if mx < 1e-9:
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

    pf = json.load(open(PROBE_F, encoding="utf-8"))
    pg = json.load(open(PROBE_G, encoding="utf-8"))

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
    log("F 基 %d 有效 / %d" % (len(valid), n_in))

    x_, y_, z_ = P[:, 0], P[:, 1], P[:, 2]
    mouth = (np.abs(x_) < 4) & (y_ > 162) & (y_ < 170)
    inner = mouth & (z_ >= 1.0) & (z_ < 4.5)

    W = np.ones(len(fb))
    wh = np.ones(nv)
    wh[inner] = args.inner_weight
    W[: n_head * 3] = np.repeat(wh, 3)
    Dw = Dv * W[:, None]
    log("唇内侧 %d 顶点, 权重 %.1f" % (inner.sum(), args.inner_weight))

    A = Dw.T @ Dw
    A += RIDGE * np.trace(A) / Dv.shape[1] * np.eye(Dv.shape[1])

    controls = pg["controls"]
    cols_pos = pg["columns"]
    cols_neg = pg["columns_neg"]

    def target(col):
        return np.concatenate([np.asarray(col[k]) for k in MESH_KEYS]) - gb

    def solve(t):
        nt = np.linalg.norm(t)
        if nt < 1e-9:
            return None, None
        tw = t * W
        b = Dw.T @ tw
        if args.solver == "qp":
            x = solve_qp(Dw, tw)
        else:
            sol = np.linalg.solve(A, b)
            hi = float(sol.max())
            s0 = min(1.0, 1.0 / hi) if hi > 1.0 else 1.0
            x = coord_descent(A, b, sol * s0)
        e = float(np.linalg.norm(Dv @ x - t) / (nt + 1e-12))
        full = np.zeros(n_in)
        for j, vi in enumerate(valid):
            full[vi] = x[j]
        return full, e

    res_pos, res_neg = {}, {}
    errs_pos, errs_neg = [], []
    dead_pos, dead_neg = [], []

    for i, meta in enumerate(controls):
        name = "%s.%s" % (meta["ctrl"], meta["attr"])

        full, e = solve(target(cols_pos[i]))
        if full is None:
            dead_pos.append(name)
        else:
            res_pos[name] = {"coef": full.tolist(), "rel_err": e}
            errs_pos.append(e)

        full, e = solve(target(cols_neg[i]))
        if full is None:
            dead_neg.append(name)
        else:
            res_neg[name] = {"coef": full.tolist(), "rel_err": e}
            errs_neg.append(e)

        if (i + 1) % 10 == 0:
            log("%d/%d" % (i + 1, len(controls)))

    log("")
    log("正向可拟合 %d, 零位移 %d %s" % (len(res_pos), len(dead_pos), dead_pos))
    log("负向可拟合 %d, 零位移 %d %s" % (len(res_neg), len(dead_neg), dead_neg))
    if errs_pos:
        log("正向误差 平均 %.4f 最大 %.4f" % (np.mean(errs_pos), np.max(errs_pos)))
    if errs_neg:
        log("负向误差 平均 %.4f 最大 %.4f" % (np.mean(errs_neg), np.max(errs_neg)))

    with open(MAP_JSON, "w", encoding="utf-8") as f:
        json.dump(
            {
                "input_count": n_in,
                "valid_inputs": [int(q) for q in valid],
                "inner_lip_weight": args.inner_weight,
                "solver": args.solver,
                "channel_order": ["%s.%s" % (m["ctrl"], m["attr"]) for m in controls],
                "channels_pos": res_pos,
                "channels_neg": res_neg,
                "dead_pos": dead_pos,
                "dead_neg": dead_neg,
            },
            f,
            ensure_ascii=False,
            indent=1,
        )
    log("写入 %s" % MAP_JSON)


if __name__ == "__main__":
    main()
