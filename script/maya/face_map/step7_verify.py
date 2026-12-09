"""step7: 端到端验证 (需先编译插件)

在 F 场景接上 doodle_face_map_node, 设语义通道, 实测唇内/唇外位移。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import maya.standalone

maya.standalone.initialize(name="python")

import maya.api.OpenMaya as om2
import maya.cmds as cmds

from config import DNA_NODE, IN_ATTR, MESHES, SCENE_F

CASES = [
    (7, "aaa", 0.777, 1.893),
    (8, "ahh", 0.854, 2.092),
    (15, "ohh", 0.581, 1.521),
]

N_IN = 251
G_CTRL_N = 27
SEM_N = 23
HEAD = MESHES["head"]


def log(m):
    print("[step7] " + m, flush=True)


def main():
    cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)
    try:
        cmds.file(str(SCENE_F), open=True, force=True, ignoreVersion=True)
    except RuntimeError:
        pass
    log("场景加载")

    node = cmds.createNode("doodle_face_map_node", name="fm")
    for k in range(N_IN):
        dst = "%s.%s[%d]" % (DNA_NODE, IN_ATTR, k)
        for s in cmds.listConnections(dst, source=True, destination=False, plugs=True) or []:
            cmds.disconnectAttr(s, dst)
        cmds.connectAttr("%s.dna_out[%d]" % (node, k), dst, force=True)
    for i in range(G_CTRL_N):
        cmds.setAttr("%s.g_ctrl[%d]" % (node, i), 0.0)
    for i in range(SEM_N):
        cmds.setAttr("%s.semantic[%d]" % (node, i), 0.0)
    log("接线完成")

    def verts():
        sl = om2.MSelectionList()
        sl.add(HEAD)
        pts = om2.MFnMesh(sl.getDagPath(0)).getPoints(om2.MSpace.kWorld)
        out = []
        for q in pts:
            out.extend((q.x, q.y, q.z))
        return out

    raw = verts()
    n = len(raw) // 3
    inner, outer = [], []
    for i in range(n):
        x, y, z = raw[i * 3], raw[i * 3 + 1], raw[i * 3 + 2]
        m = abs(x) < 4 and 162 < y < 170
        inner.append(m and 1.0 <= z < 4.5)
        outer.append(m and z >= 4.5)
    log("唇内 %d 唇外 %d" % (sum(inner), sum(outer)))
    log("%-8s %9s %9s %9s %9s %6s" % ("通道", "唇内实测", "唇内目标", "唇外实测", "唇外目标", "饱和"))
    for idx, label, t_in, t_out in CASES:
        for i in range(SEM_N):
            cmds.setAttr("%s.semantic[%d]" % (node, i), 0.0)
        cmds.setAttr("%s.semantic[%d]" % (node, idx), 10.0)
        cur = verts()
        di = do = 0.0
        for i in range(n):
            dx = cur[i * 3] - raw[i * 3]
            dy = cur[i * 3 + 1] - raw[i * 3 + 1]
            dz = cur[i * 3 + 2] - raw[i * 3 + 2]
            d = (dx * dx + dy * dy + dz * dz) ** 0.5
            if inner[i]:
                di = max(di, d)
            if outer[i]:
                do = max(do, d)
        sat = sum(1 for k in range(N_IN)
                  if (lambda v: v <= 1e-9 or v >= 1 - 1e-9)(cmds.getAttr("%s.dna_out[%d]" % (node, k))))
        log("%-8s %9.3f %9.3f %9.3f %9.3f %6d" % (label, di, t_in, do, t_out, sat))


try:
    main()
finally:
    maya.standalone.uninitialize()
