# Replaying the C++ curve pipeline in Python with real points

The point of the replay is to prove or refute a hypothesis about the exporter using the **user's real point sequence**, never a synthetic curve alone.

## Get the real points

1. Dump the exported `.abc` with the reader (references/abcread-main.cpp) and take a specific curve's `positions` — this is the exporter's actual output.
2. To test the resample/fit stage itself, take the real **resampled** sequence for that curve (the input to `fit_controls`) — the replay is only decisive when it is fed exactly what the exporter feeds.
3. Guide source CVs can be cross-checked from the `.xgen` (references/xgen-abnf.md) to separate "groom data is broken" from "export refit is broken": parse point rows as lines with exactly three floats, not by header counts.

## Copy the functions verbatim

Read and reproduce, line for line, from the ecosystem source (`xgen_curve.cpp` for `make_export_knots`, `find_span`, `de_boor`, `fit_controls`, `solve_dense`, `resample`; `export_xgen_abc.cpp` for the caller and any guide-side knot builder):

- `make_export_knots(n)` — level-3 default knots for `n` points, with the last value repeated (clamp).
- `find_span(n, d, u, knots)` — returns `n-1` when `u >= k[n]`, `d` when `u <= k[d]`, else bisection.
- `de_boor` — level-3 evaluation used for both curve sampling and basis rows.
- `fit_controls` / `solve_dense` — build the basis matrix from the parameter list, Gaussian-eliminate, return control points.
- `resample` — chord-length reparameterisation, target count, and the fit call.

Keep the Python close enough that changing a C++ constant forces a Python change; that is what makes the replay evidence.

## Outputs to print

For each real curve/point count `n`:

```
real points n = <n>
input  bbox  x=[..] y=[..] z=[..]
pivots  min=<..> max=<..> ratio=<..>
solved ctrl bbox x=[..] y=[..] z=[..]
overshoot per axis: x <..> y <..> z <..>   (0.000 when inside input bbox)
```

Interpretation:

- `ratio` growing steeply with `n` (e.g. 22 at n≈23, ~5e3 at n≈58, ~1e11–3e11 at n≈171) means the interpolation matrix is ill-conditioned, not merely sparse.
- Positive overshoot of the solved controls outside the input bbox reproduces the visible explosion; report the raw control values as well (e.g. `y` solved as 18531 / -8696 / 2759 for an input range 77..197) so the magnitude is unambiguous.
- If the knot vector's own self-consistency (count == n+4, clamped ends, contiguous internal integers) holds and overshoot only appears after the solve, the knot writer is exonerated.

## Sanity checks before trusting a replay

- Re-evaluate the "fitted" curve at the data parameters and compare with the input points (a self-consistency error in the hundreds means the parameterisation assumption — not the exporter — is wrong).
- Compare resampled polyline length against the guide polyline length; a large deviation points at resample, not at the knot vector.
- If a replay direction needs a different parameterisation, that is a hypothesis to test with the pivot ratio printed for **both** variants; do not adopt it because the formula looks better.
