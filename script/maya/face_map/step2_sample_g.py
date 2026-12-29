"""step2: 在 G 场景采样控制器 -> 网格顶点位移

每个通道采两次: 置 +1 和置 -1。
正向与负向在简单绑定里通常是两套不同表情, 因此分开采集、分开拟合。
G 的牙齿是 Shangya_m + XiaYa_m 两块, 拼接成 teeth。
输出: probe_g_new_verts.json
"""
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import maya.standalone

maya.standalone.initialize(name="python")

import maya.api.OpenMaya as om2
import maya.cmds as cmds

from config import CHANNEL_COUNT, G_MESHES, G_ROOT, PROBE_VALUE, SCENE_G, WIDE_GUI, WORK

SKIP = {
    "visibility", "displayOrder", "lodVisibility", "intermediateObject",
    "template", "ghosting", "overrideEnabled", "overrideDisplayType",
    "overrideLevelOfDetail", "overrideShading", "overrideTexturing",
    "overridePlayback", "overrideVisible", "overrideViewer", "hiddenInOutliner",
    "xray", "renderable", "boundingBox", "displayHandle", "displayLocalAxis",
    "displayRotatePivot", "displayScalePivot", "rotateX", "rotateY", "rotateZ",
    "scaleX", "scaleY", "scaleZ", "translateZ", "shearXY", "shearXZ", "shearYZ",
    "rotatePivot", "rotatePivotTranslate", "scalePivot", "scalePivotTranslate",
}

SKIP_CTRL_ATTR = {
    ("ctrlPhonemes_M", "multipliers"),
}


def log(m):
    print("[step2] " + m, flush=True)


def verts_of(path):
    sl = om2.MSelectionList()
    sl.add(path)
    pts = om2.MFnMesh(sl.getDagPath(0)).getPoints(om2.MSpace.kWorld)
    out = []
    for q in pts:
        out.extend((q.x, q.y, q.z))
    return out


def collect_controls(root):
    groups = sorted(cmds.listRelatives(root, children=True, type="transform", fullPath=True) or [])
    out = []
    for g in groups:
        for k in sorted(cmds.listRelatives(g, children=True, type="transform", fullPath=True) or []):
            kname = k.split("|")[-1]
            keyable = cmds.listAttr(k, keyable=True) or []
            attrs = [a for a in keyable if a not in SKIP and (kname, a) not in SKIP_CTRL_ATTR]
            for a in sorted(attrs):
                out.append((k, kname, a))
    return out


def main():
    t0 = time.time()
    try:
        cmds.file(str(SCENE_G), open=True, force=True, ignoreVersion=True)
    except RuntimeError:
        log("open 抛异常(缺失插件), 场景已加载")

    for k, v in G_MESHES.items():
        if not cmds.objExists(v):
            raise RuntimeError("缺少网格 %s: %s" % (k, v))

    if not cmds.objExists(G_ROOT):
        raise RuntimeError("缺少控制器根 %s" % G_ROOT)

    def snap():
        out = {k: verts_of(v) for k, v in G_MESHES.items() if not k.startswith("teeth_")}
        flat = []
        for k in ("teeth_up", "teeth_lo"):
            flat.extend(verts_of(G_MESHES[k]))
        out["teeth"] = flat
        return out

    paths = snap()
    log("网格 %s" % {k: len(v) // 3 for k, v in paths.items()})

    ctrls = collect_controls(G_ROOT)
    sampled = [(p, kn, a) for p, kn, a in ctrls if kn + "." + a not in WIDE_GUI]
    expected = CHANNEL_COUNT - len(WIDE_GUI)
    log("采样控制器属性 %d 个" % len(sampled))
    if len(sampled) != expected:
        log("警告: 期望 %d 个采样通道, 实际 %d" % (expected, len(sampled)))

    def reset():
        for p, _, a in ctrls:
            try:
                cmds.setAttr("%s.%s" % (p, a), 0.0)
            except Exception:
                pass

    reset()
    base = snap()
    log("基准已采 %s" % {k: len(v) // 3 for k, v in base.items()})

    cols = []
    cols_neg = []
    meta = []
    for i, (p, kn, a) in enumerate(sampled):
        reset()
        cmds.setAttr("%s.%s" % (p, a), PROBE_VALUE)
        cols.append(snap())
        reset()
        cmds.setAttr("%s.%s" % (p, a), -PROBE_VALUE)
        cols_neg.append(snap())
        meta.append({"ctrl": kn, "attr": a, "path": p})
        if (i + 1) % 10 == 0:
            log("%d/%d %.0fs" % (i + 1, len(sampled), time.time() - t0))

    reset()
    back = snap()
    d = max(max(abs(x - y) for x, y in zip(base[k], back[k])) for k in paths)
    log("全零回归 %.9f" % d)

    def max_disp(c):
        mx = 0.0
        for k in paths:
            b = base[k]
            v = c[k]
            for j in range(0, len(b), 3):
                dd = (
                    (v[j] - b[j]) ** 2 + (v[j + 1] - b[j + 1]) ** 2 + (v[j + 2] - b[j + 2]) ** 2
                ) ** 0.5
                if dd > mx:
                    mx = dd
        return mx

    nz = [max_disp(c) for c in cols]
    nz_neg = [max_disp(c) for c in cols_neg]

    log("")
    log("%-3s %-24s %-18s %10s %10s" % ("#", "控制器", "属性", "+1 位移", "-1 位移"))
    for i, m in enumerate(meta):
        log("%-3d %-24s %-18s %10.5f %10.5f" % (i, m["ctrl"], m["attr"], nz[i], nz_neg[i]))

    dead = [meta[i]["ctrl"] + "." + meta[i]["attr"] for i in range(len(nz)) if nz[i] <= 1e-6]
    dead_neg = [meta[i]["ctrl"] + "." + meta[i]["attr"] for i in range(len(nz_neg)) if nz_neg[i] <= 1e-6]
    log("")
    log("+1 有位移 %d / %d, 零位移 %s" % (len(nz) - len(dead), len(nz), dead))
    log("-1 有位移 %d / %d, 零位移 %s" % (len(nz_neg) - len(dead_neg), len(nz_neg), dead_neg))

    out = WORK / "probe_g_new_verts.json"
    with open(out, "w", encoding="utf-8") as f:
        json.dump(
            {
                "meshes": {k: len(v) // 3 for k, v in base.items()},
                "controls": meta,
                "input_count": len(meta),
                "base": base,
                "columns": cols,
                "columns_neg": cols_neg,
            },
            f,
        )
    log("写入 %s (%.1f MB) %.0fs" % (out, out.stat().st_size / 1048576, time.time() - t0))


try:
    main()
finally:
    maya.standalone.uninitialize()
