---
name: maya-dna-facial-rig-wiring
description: Builds or rebuilds a Maya DNA-driven facial rig with mayapy standalone, wiring the DoodleADVFace controllers (optionally through doodle_face_map) into doodle_dna_calib, driving FACIAL joints, saving the .ma and verifying it by reopening; use when a face rig must be rewired, has a neutral-pose offset, shows joints not driven, or someone asks to bypass doodle_face_map, wire g_ctrl/semantic directly, or 重建面部 DNA 驱动场景.
whenToUse: The user wants to build/rebuild the Doodle Maya facial DNA driven scene headless (mayapy standalone), rewire ctrl* -> doodle_face_map -> doodle_dna_calib -> FACIAL joints, remove doodle_face_map and drive doodle_dna_calib's g_ctrl[27]/semantic[23] straight from the controllers, or debug a rebuilt scene whose neutral pose differs from the official baseline or whose output_join_* appears unconnected.
user-invocable: true
---

# Maya DNA facial rig wiring

Wire controllers → (optional `doodle_face_map`) → `doodle_dna_calib` → FACIAL joints in a
headless mayapy session, save the `.ma`, then re-open it and prove neutral pose, index layout,
joint hierarchy and drive chain are correct. Reference numbers from the source rig:
50 controllers, `face_map` 50→174, `g_ctrl` 27 + `semantic` 23 channels, 870 DNA joints /
840 skinned joints, 7560 `output_join_*` connections, sparse index count 2610, max index 7823.

## Steps

### 1. Pin the headless environment

For every mayapy invocation set exactly these three variables, or the plugin fails to load:

```bash
cd "E:/Doodle/build/maya/_scan" \
  && export MAYA_APPDATA="E:/Doodle/build/maya/_scan/maya_prefs" \
  && export MAYA_MODULE_PATH="<工作区上一级>/build/<分支>/Ninja_RelWithDebInfo/plug/maya" \
  && export PATH="<工作区上一级>/build/<分支>/Ninja_RelWithDebInfo/bin:$PATH" \
  && "C:/Program Files/Autodesk/Maya2024/bin/mayapy.exe" <script.py>
```

`mtoa` / `setPluginResource( "retargeterNodes", "rDeregisterNodeError" ...)` messages during
`cmds.file(..., open=True)` are harmless load warnings — do not chase them; only real Python
tracebacks matter.

### 2. Read the plugin source before wiring

Confirm shapes instead of guessing (see [references/doodle-node-facts.md](references/doodle-node-facts.md)):

```bash
cd "E:/Doodle/src/maya_plug/node" \
  && grep -n "dna_out" face_map_node.cpp | head -6 \
  && grep -n "k_input_count\|k_channel_count" ../data/face_map_data.h | head -3 \
  && grep -n "g_ctrl\|semantic" dna_calib_node.cpp | head -8
```

`doodle_face_map` outputs `dna_out[]` (174 elements); `doodle_dna_calib` uses `g_ctrl` (27) and
`semantic` (23) with the same channel semantics as `face_map` inputs — that is why a direct
rewire is legitimate.

### 3. Scan that the controllers exist

Open the source scene in standalone, build the `g_ctrl`/`semantic` mapping list (50 entries), and
check each `DoodleADVFace:ctrl<Name>.<attr>` with `cmds.objExists`. Expect `缺失 0: []`. Keep the
exact (ctrl, attr) order — it defines which channel each controller feeds.

### 4. Zero the controller baselines *first*

Before connecting anything, dump every controller value
(`xform` translate/rotate for each mapped control) and print the non-zero ones. In the source
scene the only offender was `DoodleADVFace:ctrlNose_L.translateY = 2.0`. Set those channels to 0
before wiring, otherwise `face_map` (and a direct `g_ctrl` feed) maps the stale base values into
DNA input and the neutral pose is off by 0.05–1.27.

Sanity check the hypothesis on the original scene before rebuilding: zero `ctrlNose_L.translateY`
and measure per-mesh vertex displacement (head 1.309287, eyeR 0.86, teeth 0.000000 in the source
rig) — that matches the observed offset and proves it is scene controller state, not wiring.

### 5. Build the scene and wire the chain

1. Load the plugin, open the (controller-zeroed) source scene.
2. Sample the **official baseline**: world-space vertex positions of `head`, `teeth`, `eyeL`,
   `eyeR` meshes (`|rig|UE4|...` paths, see the reference) before touching anything.
3. Create `doodle_face_map1` and `doodle_dna_calib1` (or only `doodle_dna_calib1`).
4. **With face_map**: for each of the 50 controllers connect ctrl.output → `face_map.g_ctrl[i]` /
   `face_map.semantic[i]`, then feed `face_map1.dna_out[0..173]` into `dna_calib1`.
5. **Without face_map** (user asked to drop it): connect the same 50 controllers straight into
   `doodle_dna_calib1.g_ctrl[0..26]` and `.semantic[0..22]`; leave `gui_control_list`
   completely unconnected (mapping mode).
6. Drive the joints: for each valid output index, `cmds.connectAttr("%s.output_join_%s[%d]" % ...)`
   to `<realJoint>.translateX/Y/Z` or `.rotateX/Y/Z`. Target the joints that the skinCluster
   actually binds (step "Pitfalls"), expect 840 joints / 7560 connections / 0 failures.
7. Capture the FACIAL joint world/base state you will assert on later.
8. Delete any temporary helper nodes (e.g. `_force_eval`) before saving: a `getAttr` used for
   force-evaluation leaves nodes behind and they show up in the delivered file.
9. `cmds.file(out, type="mayaAscii", save=True)` to the target `.ma`.

### 6. Verify the chain before saving

- Inputs: controllers connected 50/50 (to face_map inputs or to `g_ctrl`+`semantic`).
- Channels: `g_ctrl` 27, `semantic` 23.
- Outputs: `getAttr(dc + ".output_join_transforms", multiIndices=True)` (and rotations) → 2610
  indices, first `[0, 1, 2, 9, 10, 11, 18, 19, 20, 27, 28, 29, 36, 37, 38]`, max 7823.
- Neutral deltas: compare each sampled mesh against the official baseline (target 0.000000).
- Motion: drive a *connected controller* (`DoodleADVFace:ctrlPhonemes_M.aaa = 10`), never a
  semantic/output channel, and confirm mesh displacement (1.5796 in the source rig). Restore 0.

### 7. Re-open the saved file and verify (mandatory)

In a fresh mayapy process: `cmds.loadPlugin("doodle_maya_2024.mll", quiet=True)`, open the saved
`.ma`, then check:

- `cmds.objExists("doodle_face_map1")` is **False** when face_map was dropped.
- controller direct inputs 50/50; `gui_control_list` connections == 0.
- sparse index enumeration as in step 6, and the count of joints whose translate/rotate are
  connected to `output_join_transforms/rotations[...]`.
- neutral vertex deltas head/teeth/eyeL/eyeR all 0.000000 (no `_force_eval` nodes present).
- `FACIAL_C_Jaw` resolves to `Spine2_M|...|FACIAL_C_Jaw` and its `translateX <- ['output_join_transforms[7236]']`
  (plus its other channels) — the drive chain survives save/reopen.

Report a table: controllers N/N, channel counts, joints/connections, neutral delta, motion delta,
temp nodes, reopen result.

## Pitfalls

- **Non-zero controller base values** (`ctrlNose_L.translateY = 2.0`) break the neutral pose.
  Zero all 50 controllers before wiring; do not "fix" the mapping.
- **`addAttr` longName `a`** collides with a Maya built-in on node `s` and throws. Use a prefixed
  name such as `zz_a` and update every `connectAttr`/`getAttr` on it (they must agree).
- **Sparse multi indices.** `output_join_*` uses `DNA joint index * 9 + attribute` as the element
  index, so only 2610 elements exist (max 7823). Looping `[0..N]` reads empty indices and makes a
  healthy rig look unconnected — always enumerate with `getAttr(..., multiIndices=True)`.
- **Several joint hierarchies share the same FACIAL names.** `cmds.ls` returns the wrong one
  (`|rig|proxy_grp|phase_grp|...` has no connections). Resolve the real set through the
  skinCluster: `cmds.listConnections(headSkinCluster + ".matrix", source=True)` style influence
  query returns 640 influences starting with `Spine2_M|spine_04|...` — wire and verify there.
- **Path-prefix heuristics misclassify the real hierarchy.** A branch written as `UE4`/`其他` may
  report `其他` for `Spine2_M|...`; trust the skinCluster influence list, not a short prefix match.
- **Never `setAttr` a semantic/output channel** for the motion test (e.g. `semantic[7]` is already
  wired to `ctrlPhonemes_M.aaa`); drive the controller instead.
- **Deleting `_force_eval` can stop source evaluation.** Nodes without downstream consumers may no
  longer evaluate, so post-save behaviour must be judged from a reopened file, not the live session.
- **`mayapy` silence** (`no output`, unknown exit) usually means a real traceback in the script;
  re-run capturing full stderr rather than retrying blindly.
- **Direct wiring mode**: `gui_control_list` must stay at 0 connections and `doodle_face_map1`
  must not exist; both are asserted on reopen.

## Verification

Done when, on the **reopened** `.ma`: `doodle_face_map1` absent (direct mode) and `gui_control_list`
has 0 connections; controllers 50/50 into `g_ctrl`+`semantic` (27/23) or into face_map; sparse
`output_join_transforms/rotations` indices enumerated via `multiIndices=True` and each connected to a
`Spine2_M|...|FACIAL_*` joint; head/teeth/eyeL/eyeR neutral delta vs official baseline 0.000000;
`ctrlPhonemes_M.aaa = 10` produces non-zero displacement (1.5796); no `_force_eval` residue.
