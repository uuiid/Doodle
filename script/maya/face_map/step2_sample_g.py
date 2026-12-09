"""step2: 在 G 场景采样控制器 -> 四网格顶点位移

G 的牙齿是 Shangya_m + XiaYa_m 两块, 拼接后与 F 的 teeth 做最近点匹配。
输出: G4_verts.json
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

from config import (
    EMOTIONS, G_MESHES, LEVELS_POS, LEVELS_SEM, PHONEMES,
    POSITION_CTRLS, POS_AXES, SCALAR_SPEC, SCENE_G, WORK,
)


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


def main():
    t0 = time.time()
    try:
        cmds.file(str(SCENE_G), open=True, force=True, ignoreVersion=True)
    except RuntimeError:
        log("open 抛异常(缺失插件), 场景已加载")

    for k, v in G_MESHES.items():
        if not cmds.objExists(v):
            raise RuntimeError("缺少网格 %s: %s" % (k, v))

    def snap():
        out = {k: verts_of(v) for k, v in G_MESHES.items() if not k.startswith("teeth_")}
        flat = []
        for k in ("teeth_up", "teeth_lo"):
            flat.extend(verts_of(G_MESHES[k]))
        out["teeth"] = flat
        return out

    b = snap()
    log("顶点: %s" % {k: len(v) // 3 for k, v in b.items()})

    def set_safe(plug, v):
        try:
            cmds.setAttr(plug, v)
            return True
        except Exception:
            return False

    def reset():
        for c, attrs in SCALAR_SPEC.items():
            for a, _ in attrs:
                set_safe(c + "." + a, 0.0)
        for p in PHONEMES:
            set_safe("ctrlPhonemes_M." + p, 0.0)
        for e in EMOTIONS:
            set_safe("ctrlEmotions_M." + e, 0.0)
        for c in POSITION_CTRLS:
            for ax in POS_AXES:
                try:
                    cmds.setAttr(c + "." + ax, 0.0)
                except Exception:
                    pass

    reset()
    base = snap()
    samples = []

    def add(ctrl, attr, kind, value):
        samples.append({"ctrl": ctrl, "attr": attr, "kind": kind, "value": value, "verts": snap()})

    for ctrl, attrs in SCALAR_SPEC.items():
        for attr, levels in attrs:
            for v in levels:
                reset()
                if set_safe("%s.%s" % (ctrl, attr), v):
                    add(ctrl, attr, "scalar", v)
                if set_safe("%s.%s" % (ctrl, attr), -v):
                    add(ctrl, attr, "scalar", -v)
        log("标量 %s (%d)" % (ctrl, len(samples)))

    for p in PHONEMES:
        for v in LEVELS_SEM:
            reset()
            if set_safe("ctrlPhonemes_M." + p, v):
                add("ctrlPhonemes_M", p, "phoneme", v)
    log("音素 (%d)" % len(samples))

    for e in EMOTIONS:
        for v in LEVELS_SEM:
            reset()
            if set_safe("ctrlEmotions_M." + e, v):
                add("ctrlEmotions_M", e, "emotion", v)
    log("情绪 (%d)" % len(samples))

    for c in POSITION_CTRLS:
        for ax in POS_AXES:
            for v in LEVELS_POS:
                for sgn in (1.0, -1.0):
                    reset()
                    try:
                        cmds.setAttr("%s.%s" % (c, ax), sgn * v)
                    except Exception:
                        continue
                    add(c, ax, "position", sgn * v)
        log("位置 %s (%d)" % (c, len(samples)))

    reset()
    back = snap()
    d = max(max(abs(a - b_) for a, b_ in zip(base[k], back[k])) for k in base)
    log("全零回归 %.9f" % d)

    out = WORK / "G4_verts.json"
    with open(out, "w", encoding="utf-8") as f:
        json.dump({"meshes": {k: len(v) // 3 for k, v in base.items()}, "base": base, "samples": samples}, f)
    log("采样 %d 写入 %s (%.1f MB) %.0fs" % (
        len(samples), out, out.stat().st_size / 1048576, time.time() - t0))


try:
    main()
finally:
    maya.standalone.uninitialize()
