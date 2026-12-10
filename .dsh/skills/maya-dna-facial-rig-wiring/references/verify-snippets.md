# Verification snippets (mayapy standalone)

All snippets assume `import maya.standalone; maya.standalone.initialize(name="python")`,
`import maya.cmds as cmds`, `cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)` and the
`MAYA_APPDATA` / `MAYA_MODULE_PATH` / `PATH` exports from SKILL.md step 1.

## Enumerate sparse multi indices

```python
dc = "doodle_dna_calib1"
for attr in ("output_join_transforms", "output_join_rotations"):
    idx = cmds.getAttr(dc + "." + attr, multiIndices=True) or []
    print(attr, "count", len(idx), "head", idx[:15], "max", max(idx) if idx else None)
    for i in idx[:300]:
        src = cmds.listConnections("%s.%s[%d]" % (dc, attr, i), plugs=True, destination=True,
                                   source=False)
        print("  ", i, "->", src)
```

Expect `count 2610`, head `[0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 28, 29, 36, 37, 38]`, max `7823`.

## Find the real (skinned) joint hierarchy

```python
skin = cmds.ls("head_lod0_mesh_skinCluster", type="skinCluster") or ["head_lod0_mesh_skinCluster"]
influences = cmds.skinCluster(skin[0], query=True, influence=True) or []
print("influences", len(influences), influences[:3])
```

Expect 640 influences starting with `Spine2_M|spine_04|...`. Never use
`cmds.ls("FACIAL_C_Jaw")` — it matches several hierarchies.

## Check a joint's incoming drive

```python
jaw = [j for j in cmds.ls(type="joint") if j.endswith("FACIAL_C_Jaw")
       and j.startswith("Spine2_M")][0]
for a in ("translateX", "translateY", "translateZ", "rotateX", "rotateY", "rotateZ"):
    print(a, "<-", cmds.listConnections(jaw + "." + a, source=True, destination=False, plugs=True))
```

Healthy output: `translateX <- ['output_join_transforms[7236]']`, other channels likewise.

## Controller baseline dump / zeroing

```python
for ctrl, attr in G_CTRL_MAPPING:  # 50 (ctrl, attr) pairs, namespace DoodleADVFace:
    plug = "DoodleADVFace:%s.%s" % (ctrl, attr)
    v = cmds.getAttr(plug)
    if abs(v) > 1e-9:
        print("non-zero", plug, v)

for ctrl, attr in G_CTRL_MAPPING:
    cmds.setAttr("DoodleADVFace:%s.%s" % (ctrl, attr), 0.0)
```

## Neutral pose delta vs official baseline

```python
def world_points(mesh_path):
    sel = om2.MSelectionList(); sel.add(cmds.ls(mesh_path)[0])
    fn = om2.MFnMesh(sel.getDependNode(0))
    return [p[:] for p in fn.getPoints(om2.MSpace.kWorld)]

neutral = {k: world_points(p) for k, p in MESHES.items()}
for k in neutral:
    d = max(abs(a - b) for a, b in zip(official[k], neutral[k]))
    print("neutral %-6s delta %.6f" % (k, d))   # target 0.000000
```

## Motion test

```python
cmds.setAttr("DoodleADVFace:ctrlPhonemes_M.aaa", 10.0)
moved = {k: world_points(p) for k, p in MESHES.items()}
print("aaa=10 max displacement", max(max(abs(a - b) for a, b in zip(neutral[k], moved[k])) for k in moved))
cmds.setAttr("DoodleADVFace:ctrlPhonemes_M.aaa", 0.0)
```

Do **not** `setAttr` `semantic[7]` (or any connected DNA input/output) — it is already driven by
`ctrlPhonemes_M.aaa`.

## Reopen checks (direct mode)

```python
cmds.file(OUT_MA, open=True, force=True)
print("face_map exists (expect False):", cmds.objExists("doodle_face_map1"))
print("gui_control_list connections (expect 0):",
      len(cmds.listConnections("doodle_dna_calib1.gui_control_list", destination=True, source=True) or []))
print("_force_eval leftovers:", cmds.ls("*_force_eval*"))
```
