# Directions that were tried on this bug — and their failure verdicts

Use this as the decision table: each row was actually attempted, and the verdict is what made it stop.

| Direction | How it was attempted | Failure verdict | Follow-up |
|---|---|---|---|
| "Knot vector drops an internal knot" | eye/count reading of `0 0 0 0 1..56 57 57 57 57` in a dumped curve | full count is 64 == nv+4, trailing `57`s are the clamp; every curve in the dump satisfied nv+4 → knot vector legal | retracted in the next turn; do not re-raise without a failing count check |
| "nv and knot count do not match → curves eat each other's knots" | compared nv with the node count of a neighbouring curve | a full dump showed each curve has `nv` points and `nv+4` knots, all contiguous | retracted; treat as a parsing misread |
| Chord-length parameterisation inside `fit_controls` | replaced the uniform params with cumulative chord-length params so the parameter grid follows real arc length | the resulting linear system became singular (duplicate/over-dense parameters in the same span) | reverted with `git checkout`; do not tune it |
| Regularisation / least-squares damping | keep uniform params, add a regularisation term to shrink control-point swing | overshoot for the real 171-point curve only dropped from ~1.8e4 to ~4.9; fidelity (curve no longer passes through the points) destroyed | scan of regularisation weights showed no acceptable value; abandoned |
| Larger / denser knots, other parameter tweaks | changes to knot density and parameter spacing | same ill-conditioning, no overshoot reduction that mattered | abandoned once the pivot ratio was understood |
| **Resampled points as control points directly** | `resample()` returns the arc-length points as linear B-spline controls, `fit_controls` no longer called | replay against the same real input reports overshoot `0.000` on every axis | kept; then deleted `fit_controls` / `de_boor_basis` / `solve_dense` after `grep` showed no external callers |

## Revert discipline

After every abandoned attempt:

```bash
git diff --stat src/maya_plug/data/xgen_curve.cpp     # must be empty
git checkout -- src/maya_plug/data/xgen_curve.cpp     # restore
git diff --stat                                       # confirm nothing experimental remains
```

Only after the tree is clean, apply the next change. Two later attempts were reverted twice before the real fix, and the intermediate regularisation edits left dead parameters behind — clean `git diff` output is the gate.
