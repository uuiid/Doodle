# .xgen guide record shape (trimmed to what the diagnosis needs)

A `.xgen` file is tab-indented text. The parts this skill touches:

```
Patches	<descriptionName>	<numPatches>
Patch	Subd
	name		<name>
	faceIds		<idx> <list of ints...>
	animCurves	<0|1>
	Guides	<Spline|...>	<numGuides>
		id			<id>
		loc			<x> <y> <z>
		<an interpolation/step tag line>
		CVs			<n>
		<x> <y> <z>
		... (point rows)
		id			<next id>
		...
endPatch
endPatches
```

Field notes from real files:

- Sections begin with `Patches\t<descName>\t<count>` and end with a line that is exactly `endPatches`; a patch block ends with `endPatch`.
- Guide sub-blocks are counted by `Guides\t<Spline>\t<count>`, but per-guide records follow the same `id` / `loc` / tag / `CVs` ordering and are most reliably walked record by record instead of by a fixed stride derived from a header count.
- Point rows are lines that split into exactly three floats. This test is far more robust than counting lines after the `CVs` header, and header counts can differ from the stored rows — always cross-check the count you parsed against the header and against the `.abc` numbers instead of trusting either alone.
- `faceIds` lists can be long on one line; do not assume one token per line.
- Read files with `encoding='utf-8', errors='replace'`; some scenes mix encodings in comments.

What this file is for in the diagnosis: extracting the guide CVs lets you compare groom source against the exported `.abc` positions and decide whether the groom data or the export-side refit produced the exploding curves.
