"""step3: F 的 teeth 顶点 -> G 的 teeth 顶点最近点匹配

G 的 teeth 是上牙+下牙拼接, F 是一整块, 两边包围盒一致。
映射求解只用到 head/eyeL/eyeR (见 config.MESH_KEYS), 本步骤用于单独检查牙齿对应关系。
输出: teeth_nn.npz (nn: F 每个顶点对应的 G 索引, nd: 匹配距离)
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import numpy as np

from config import PROBE_F, PROBE_G, WORK


def main():
    pf = json.load(open(PROBE_F, encoding="utf-8"))
    pg = json.load(open(PROBE_G, encoding="utf-8"))

    ft = np.asarray(pf["base"]["teeth"]).reshape(-1, 3)
    gt = np.asarray(pg["base"]["teeth"]).reshape(-1, 3)
    print("[step3] F teeth %d, G teeth %d" % (len(ft), len(gt)))

    nn = np.empty(len(ft), dtype=np.int64)
    nd = np.empty(len(ft))
    chunk = 512
    for s in range(0, len(ft), chunk):
        e = min(s + chunk, len(ft))
        d = np.linalg.norm(ft[s:e, None, :] - gt[None, :, :], axis=2)
        nn[s:e] = d.argmin(axis=1)
        nd[s:e] = d.min(axis=1)

    print("[step3] 最近点距离 max %.6f mean %.6f median %.6f" % (nd.max(), nd.mean(), np.median(nd)))
    for thr in (0.001, 0.05, 0.5):
        print("[step3]   距离 < %.3f: %d (%.1f%%)" % (thr, int((nd < thr).sum()), 100.0 * (nd < thr).mean()))

    used = len(set(nn.tolist()))
    print("[step3] 覆盖 G 顶点 %d / %d" % (used, len(gt)))

    out = WORK / "teeth_nn.npz"
    np.savez_compressed(out, nn=nn, nd=nd)
    print("[step3] 写入 %s" % out)


if __name__ == "__main__":
    main()
