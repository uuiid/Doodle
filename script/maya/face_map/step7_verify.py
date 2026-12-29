"""step7: 端到端验证 (需先编译插件)

在 F 场景接上 doodle_dna_calib_node, 用 g_ctrl/semantic 直接驱动,
实测每个通道在正视/负向下的关节变化数与网格位移。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import maya.standalone

maya.standalone.initialize(name="python")

import maya.api.OpenMaya as om2
import maya.cmds as cmds

from config import CHANNEL_COUNT, DNA_FILE, MESHES, SCENE_OUT, SEM_OFFSET

HEAD = MESHES["head"]
DC = "doodle_dna_calib_v"
NODE = "doodle_dna_calib1"


def log(m):
    print("[step7] " + m, flush=True)


def verts():
    sl = om2.MSelectionList()
    sl.add(HEAD)
    pts = om2.MFnMesh(sl.getDagPath(0)).getPoints(om2.MSpace.kWorld)
    out = []
    for q in pts:
        out.extend((q.x, q.y, q.z))
    return out


def main():
    cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)
    try:
        cmds.file(str(SCENE_OUT), open=True, force=True, ignoreVersion=True)
    except RuntimeError:
        pass
    log("场景加载 %s" % SCENE_OUT.name)

    if cmds.objExists(DC):
        cmds.delete(DC)
    if cmds.objExists(NODE):
        node = NODE
        log("复用场景已接好的节点 %s" % NODE)
    else:
        node = cmds.createNode("doodle_dna_calib_node", name=DC)
        cmds.setAttr(node + ".dna_file_path", str(DNA_FILE), type="string")
        log("场景无可用节点, 新建 %s(未接骨骼, 网格位移将恒为 0)" % DC)

    def drive(idx, v):
        dst = "%s.g_ctrl[%d]" % (node, idx) if idx < SEM_OFFSET else "%s.semantic[%d]" % (node, idx - SEM_OFFSET)
        src = cmds.listConnections(dst, source=True, destination=False, plugs=True) or []
        try:
            if src:
                cmds.setAttr(src[0], v)
            else:
                cmds.setAttr(dst, v)
            return True
        except RuntimeError:
            return False

    for k in range(CHANNEL_COUNT):
        drive(k, 0.0)
    log("通道已归零")

    s = cmds.createNode("network", name=DC + "_force")
    for i in range(3):
        cmds.addAttr(s, longName="zz%d" % i, keyable=True, attributeType="double")
        cmds.connectAttr("%s.output_join_transforms[%d]" % (node, i), "%s.zz%d" % (s, i), force=True)
    cmds.getAttr(s + ".zz0")
    log("节点已建并接上求值触发")

    out_idx = cmds.getAttr(node + ".output_join_transforms", multiIndices=True) or []
    raw = verts()
    base = {i: cmds.getAttr("%s.output_join_transforms[%d]" % (node, i)) for i in out_idx}

    def channel_name(idx):
        dst = "%s.g_ctrl[%d]" % (node, idx) if idx < SEM_OFFSET else "%s.semantic[%d]" % (node, idx - SEM_OFFSET)
        src = cmds.listConnections(dst, source=True, destination=False, plugs=True) or []
        return src[0].split(":")[-1] if src else "channel %d" % idx

    log("")
    log("%-3s %-30s %8s %8s %8s" % ("#", "通道", "+1 关节", "-1 关节", "网格位移"))
    for idx in (0, 8, 16, 23, 35, 46, 47, 52, 53, SEM_OFFSET, SEM_OFFSET + 8):
        ok_a = drive(idx, 1.0)
        a = {i: cmds.getAttr("%s.output_join_transforms[%d]" % (node, i)) for i in out_idx}
        va = verts()
        ok_b = drive(idx, -1.0)
        b = {i: cmds.getAttr("%s.output_join_transforms[%d]" % (node, i)) for i in out_idx}
        drive(idx, 0.0)

        na = sum(1 for i in out_idx if abs(a[i] - base[i]) > 1e-9) if ok_a else -1
        nb = sum(1 for i in out_idx if abs(b[i] - base[i]) > 1e-9) if ok_b else -1
        disp = max(
            (
                (va[j] - raw[j]) ** 2 + (va[j + 1] - raw[j + 1]) ** 2 + (va[j + 2] - raw[j + 2]) ** 2
            ) ** 0.5
            for j in range(0, len(raw), 3)
        ) if ok_a else 0.0
        log("%-3d %-30s %8d %8d %8.4f" % (idx, channel_name(idx), na, nb, disp))

    log("")
    log("-1 显示 -1 表示该控制器不接受负值(属性有最小值限制)")
    log("关节数为 0 说明该方向没有形变, 见 step2 的 -1 零位移列表")


try:
    main()
finally:
    maya.standalone.uninitialize()
