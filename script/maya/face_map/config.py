"""face_map 配置: 路径、网格、控制器通道、区域定义

所有脚本统一从这里读取参数，避免路径散落。
"""
from pathlib import Path

ROOT = Path(r"E:\Doodle")
MAYA_BIN = Path(r"C:\Program Files\Autodesk\Maya2024\bin\mayapy.exe")

SCENE_F = ROOT / "build" / "maya" / "Ch001F_rig_zsf.ma"
SCENE_G = ROOT / "build" / "maya" / "Ch001G_rig_zsf.ma"
DNA_FILE = ROOT / "build" / "maya" / "head_06.dna"
WORK = ROOT / "build" / "maya" / "_scan"

DNA_NODE = "MetaHumanDNACalib"
IN_ATTR = "Input_Controls"
INPUT_COUNT = 251

MESHES = {
    "head": "|rig|UE4|Geometry|MoMing|RenTi_grp|head_lod0_mesh|head_lod0_meshShape",
    "teeth": "|rig|UE4|Geometry|MoMing|RenTi_grp|teeth_lod0_mesh|teeth_lod0_meshShape",
    "eyeL": "|rig|UE4|Geometry|MoMing|RenTi_grp|eyeLeft_lod0_mesh|eyeLeft_lod0_meshShape",
    "eyeR": "|rig|UE4|Geometry|MoMing|RenTi_grp|eyeRight_lod0_mesh|eyeRight_lod0_meshShape",
}

G_MESHES = {
    "head": "|rig|UE4|Geometry|MoMing|RenTi_grp|head_lod0_mesh|head_lod0_meshShape",
    "eyeL": "|rig|UE4|Geometry|MoMing|RenTi_grp|eyeLeft_lod0_mesh|eyeLeft_lod0_meshShape",
    "eyeR": "|rig|UE4|Geometry|MoMing|RenTi_grp|eyeRight_lod0_mesh|eyeRight_lod0_meshShape",
    "teeth_up": "|rig|UE4|Geometry|MoMing|RenTi_grp|Shangya_m|Shangya_mShape",
    "teeth_lo": "|rig|UE4|Geometry|MoMing|RenTi_grp|XiaYa_m|XiaYa_mShape",
}

LEVELS_SCALAR = (2.0, 4.0, 6.0, 8.0, 10.0)
LEVELS_BIPOLAR = (-10.0, -5.0, 5.0, 10.0)
LEVELS_POS = (0.5, 1.0, 2.0)
LEVELS_SEM = (3.0, 6.0, 10.0)

SCALAR_SPEC = {
    "ctrlBrow_L": [("outerUpDown", LEVELS_SCALAR), ("squeeze", LEVELS_SCALAR)],
    "ctrlBrow_R": [("outerUpDown", LEVELS_SCALAR), ("squeeze", LEVELS_SCALAR)],
    "ctrlEye_L": [("blink", LEVELS_SCALAR), ("squint", LEVELS_SCALAR),
                  ("iris", (-5.0, 5.0, 10.0)), ("pupil", (-5.0, 5.0, 10.0))],
    "ctrlEye_R": [("blink", LEVELS_SCALAR), ("squint", LEVELS_SCALAR),
                  ("iris", (-5.0, 5.0, 10.0)), ("pupil", (-5.0, 5.0, 10.0))],
    "ctrlMouth_M": [
        ("upperPress", LEVELS_BIPOLAR), ("lowerPress", LEVELS_BIPOLAR),
        ("upperSqueeze", LEVELS_BIPOLAR), ("lowerSqueeze", LEVELS_BIPOLAR),
        ("upperRoll", LEVELS_BIPOLAR), ("lowerRoll", LEVELS_BIPOLAR),
        ("upperPucker", LEVELS_BIPOLAR), ("lowerPucker", LEVELS_BIPOLAR),
        ("jawForward", LEVELS_BIPOLAR), ("jawSide", LEVELS_BIPOLAR),
        ("lipSide", LEVELS_BIPOLAR),
    ],
}

PHONEMES = ["aaa", "eh", "ahh", "ohh", "uuu", "iee", "rrr", "www",
            "sss", "fff", "tth", "mbp", "ssh", "schwa", "gk", "lntd"]
EMOTIONS = ["happy", "angry", "sad", "surprise", "fear", "disgust", "contempt"]
POSITION_CTRLS = ["ctrlCheek_L", "ctrlCheek_R", "ctrlNose_L", "ctrlNose_R"]
POS_AXES = ("translateX", "translateY", "translateZ")

INNER_LIP_WEIGHT = 6.0
RIDGE = 1e-6


def inner_lip_mask(points, n_head):
    """唇内侧区域: |x|<4, 162<y<170, 1.0<=z<4.5 (仅头部顶点)"""
    import numpy as np

    P = points[: n_head * 3].reshape(-1, 3)
    mouth = (np.abs(P[:, 0]) < 4) & (P[:, 1] > 162) & (P[:, 1] < 170)
    return mouth & (P[:, 2] >= 1.0) & (P[:, 2] < 4.5)


def _regions():
    import numpy as np

    return {
        "额头": lambda x, y, z: (y > 176) & (np.abs(x) < 12) & (z > 2),
        "眉": lambda x, y, z: (y > 173) & (y <= 176) & (np.abs(x) < 9) & (z > 3),
        "眼周": lambda x, y, z: (y > 170) & (y <= 174) & (np.abs(x) > 0.8) & (np.abs(x) < 7) & (z > 3),
        "鼻": lambda x, y, z: (np.abs(x) < 2.5) & (y > 167) & (y < 172) & (z > 5),
        "颊": lambda x, y, z: (np.abs(x) > 3) & (np.abs(x) < 9) & (y > 165) & (y < 171) & (z > 3),
        "唇外": lambda x, y, z: (np.abs(x) < 4) & (y > 162) & (y < 170) & (z >= 4.5),
        "唇内": lambda x, y, z: (np.abs(x) < 4) & (y > 162) & (y < 170) & (z >= 1.0) & (z < 4.5),
        "下巴": lambda x, y, z: (np.abs(x) < 5) & (y > 158) & (y < 163) & (z > 3),
    }


def regions():
    return _regions()
