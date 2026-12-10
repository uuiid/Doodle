# Doodle Maya DNA node facts (from source)

Verified against `E:/Doodle/src/maya_plug/node/*.cpp` and `E:/Doodle/src/maya_plug/data/face_map_data.h`
and against a live `doodle_maya_2024.mll` in Maya 2024 (mayapy).

## doodle_face_map_node

- Output attribute: `dna_out` (short name `dno`), `MFnNumericData::kDouble`, created with default 0.0,
  created as an **array** (`cmds.getAttr(fm + ".dna_out", multiIndices=True)`).
- Data width: 174 channels (`face_map_data.h`, `k_input_count` / `k_channel_count`).
- Inputs used by the rig: `g_ctrl` (27) and `semantic` (23) — the same 50 slots the 50
  `DoodleADVFace:ctrl*` attributes map to.

## doodle_dna_calib_node

- Attributes: `g_ctrl` (long name `g_ctrl`, short `gct`), `semantic`; plus `gui_control_list`
  (leave unconnected to use the mapping mode) and the outputs `output_join_transforms`,
  `output_join_rotations` (also `output_join_scales` in some revisions — check `dna_calib_node.cpp`).
- Contains RigLogic; it solves DNA directly, so it can replace `doodle_face_map` when fed the same
  channels.
- Channel counts: `g_ctrl` = 27, `semantic` = 23 (identical semantics to `face_map`).

### Output element indexing (critical)

The node loops `for (std::size_t i = 0; i < l_total_rows; ...)` where `l_total_rows = joints * 9`
and writes with `addElement(static_cast<unsigned int>(i), &l_status)` split by `switch (l_attr)`
into the three arrays (0/1/2 → transforms, 3/4/5 → rotations, 6/7/8 → the third array).

Consequence: each array only receives a third of the rows, but the element index is the raw `i`,
so indices are **sparse**:

```
[0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 28, 29, 36, 37, 38, ...]
```

- element count per array: 2610 (870 DNA joints × 3)
- max index: 7823 (≈ 869 × 9 + 2)
- index formula: `DNA joint index * 9 + attribute`

Indices used by the reference rig (see `[F]` output in the trajectory): `FACIAL_C_Jaw` is driven by
`output_join_transforms[7236]` (translateX) and following indices for the remaining channels.

## Scene inventory (reference rig)

| Item | Value |
|---|---|
| Controllers | 50 `DoodleADVFace:ctrl*` attributes (27 g_ctrl + 23 semantic) |
| DNA joints | 870 |
| Skinned joints | 840 |
| Connections | 7560 (`840 × 9`) |
| face_map outputs | 174 |
| Sparse index count | 2610 |
| Motion test | `ctrlPhonemes_M.aaa = 10` → 1.5796 displacement |

## Mesh node paths used for vertex sampling

```
head  : |rig|UE4|Geometry|MoMing|RenTi_grp|head_lod0_mesh|head_lod0_meshShape
teeth : |rig|UE4|... (teeth_lod0 mesh) — confirm with cmds.ls("*teeth*Shape") on the source scene
eyeL  : |rig|UE4|... (eye left mesh)    — confirm with cmds.ls("*eye*L*Shape")
eyeR  : |rig|UE4|... (eye right mesh)   — confirm with cmds.ls("*eye*R*Shape")
```

Resolve each with `cmds.ls(path)[0]` before use; sample points with
`maya.api.OpenMaya.MFnMesh(...).getPoints(om2.MSpace.kWorld)`.

## Real joint hierarchy

The skinCluster on `head_lod0_mesh` (`head_lod0_mesh_skinCluster`) has 640 influences; the first
entries are `Spine2_M|spine_04`, `Spine2_M|spine_04|spine_05|clavicle_...`. Full paths look like:

```
Spine2_M|spine_04|spine_05|neck_01|FACIAL_C_Neck1Root|FACIAL_C_NeckB
Spine2_M|spine_04|spine_05|neck_01|neck_02|head|FACIAL_C_FacialRoot|FACIAL_C_Jaw
```

Other hierarchies in the same file (`|rig|proxy_grp|phase_grp|spine_04|...`, `|rig|UE4|...`) carry the
same joint names but are **not** skinned; wiring or checking them yields empty connection lists.
