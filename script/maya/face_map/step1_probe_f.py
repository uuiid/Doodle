"""step1: 在 F 场景探测 DNA GUI 输入 -> 网格顶点位移

逐个把 gui_control_list 置 1, 记录 head/eyeL/eyeR/teeth 的世界坐标,
得到 174 个 GUI 基向量。求解映射时用它们作为被拟合的目标。
输出: probe_gui_verts.json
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

from config import DNA_FILE, DNA_NODE, IN_ATTR, MESHES, SCENE_F, WORK


def log(m):
    print("[step1] " + m, flush=True)


def verts_of(path):
    sl = om2.MSelectionList()
    sl.add(path)
    pts = om2.MFnMesh(sl.getDagPath(0)).getPoints(om2.MSpace.kWorld)
    out = []
    for q in pts:
        out.extend((q.x, q.y, q.z))
    return out


def main():
    t0 = time.time()
    try:
        cmds.file(str(SCENE_F), open=True, force=True, ignoreVersion=True)
    except RuntimeError:
        log("open 抛异常(缺失插件), 场景已加载")

    if cmds.objExists(DNA_NODE):
        p = cmds.getAttr(DNA_NODE + ".dna_File_Path")
        if not Path(p).is_file():
            cmds.setAttr(DNA_NODE + ".dna_File_Path", str(DNA_FILE), type="string")

    paths = {k: v for k, v in MESHES.items() if cmds.objExists(v)}
    log("网格: %s" % {k: len(verts_of(v)) // 3 for k, v in paths.items()})
    if len(paths) != len(MESHES):
        raise RuntimeError("缺少网格, 期望 %s" % list(MESHES))

    count = cmds.getAttr("%s.%s" % (DNA_NODE, IN_ATTR), size=True)
    log("DNA 输入 %d" % count)
    ins = ["%s.%s[%d]" % (DNA_NODE, IN_ATTR, k) for k in range(count)]
    for pl in ins:
        for s in cmds.listConnections(pl, source=True, destination=False, plugs=True) or []:
            cmds.disconnectAttr(s, pl)

    def snap():
        return {k: verts_of(v) for k, v in paths.items()}

    def zero():
        for pl in ins:
            cmds.setAttr(pl, 0.0)

    zero()
    base = snap()
    log("基准: %s" % {k: len(v) // 3 for k, v in base.items()})

    cols = []
    for k in range(count):
        zero()
        cmds.setAttr(ins[k], 1.0)
        cols.append(snap())
        if (k + 1) % 25 == 0:
            log("%d/%d %.0fs" % (k + 1, count, time.time() - t0))

    zero()
    back = snap()
    d = max(max(abs(a - b) for a, b in zip(base[k], back[k])) for k in paths)
    log("全零回归 %.9f" % d)

    nz = []
    for c in cols:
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
        nz.append(mx)
    log("有位移 %d / %d, 最大 %.5f" % (sum(1 for x in nz if x > 1e-6), len(nz), max(nz)))

    out = WORK / "probe_gui_verts.json"
    with open(out, "w", encoding="utf-8") as f:
        json.dump(
            {
                "meshes": {k: len(v) // 3 for k, v in base.items()},
                "input_count": count,
                "base": base,
                "columns": cols,
            },
            f,
        )
    log("写入 %s (%.1f MB) %.0fs" % (out, out.stat().st_size / 1048576, time.time() - t0))


try:
    main()
finally:
    maya.standalone.uninitialize()
