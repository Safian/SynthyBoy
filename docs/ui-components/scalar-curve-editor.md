# ScalarCurveEditor (the NOTE / VELO curve editor)

## What it is
`ScalarCurveEditor` edits the transfer curves for modulation sources Note (24) and Velocity (23). The [Note and Velo tabs](screens/filter.md#note-and-velo) share the editor through `setSource`. The graph shows point handles. Native cells show the selected point, LEGATO, read-only GLIDE and the routes using the source.

## Files
- `shell-mpc/ui/scalar_curve_editor.h`: `scurve::ScalarCurve` (model), `scurve::History` (undo), `ScalarCurveCanvas` (graph and touch), `ScalarCurveEditor` (the screen, a `Component`), `ScalarCurveEvent`.
- `shell-mpc/overlay/scalar_curve_ui.h`: `ScalarCurveUi` (page logic: read, throttled write, Q targets, USED BY scan, the live marker from `IInstanceView::lastPlayed`). `filter_ui.h` owns one instance per source.
- `ScalarUsedByList` specifies native readout geometry. `drawLive` / `setMarker` draw the current x position and dot outside the cached graph.
- `IInstanceView::setScalarCurve (which, points)` (`instance_view.h`), request / poll in `synthyboy_mpc_content.inc` (`requestScalarCurve`, `scalarCurvePoll`).
- Needs the core (`synthyboy/shapes/shape.h`): link `synthyboy_core`; not part of `ui.h`.

## Native USED BY rows

Each row on Note and Velo has one passive two-frame dot image. The amount text is present for both active and bypassed routes, so its presence gate shows the dot even for a zero amount and hides it on an unused row. The active destination gate selects frame 1 (the page colour) or frame 0 (bypassed). Destination labels have separate static text colours. The presenter writes the name to exactly one label and clears the other.

## The data
The points are CONTENT (`StateContent::velocityCurve` / `noteCurve`, `kMaxCurvePoints` = 64), not parameters: x, y 0 to 1, `power` -20 to 20 = the bend of the segment after the point. An EMPTY vector is the identity. Only the two keys `curve.velocity.legato` / `curve.note.legato` (0 / 1) are parameters. Decisions:
- The identity is always the two points (0, 0), (1, 1) with power 0 in the editor and the EMPTY vector in the content (`ScalarCurveUi::contentOf`); a curve edited back to exactly that collapses to empty.
- The first x is 0 and the last x is 1 (fixed, the engine's `ShapeData::sanitize` forces it); the ends move in y only; a middle point keeps `kMinGap` = 0.01 of the width from its neighbours (the loaded content may have equal x, a vertical step: it stays editable by y).
- The value at x is the engine's own: the points go through `shapes::ShapeData` (`sanitize`, `bake` 2048, `evaluateTable`), the code of `synth::ContentHub::publish` and `Voice::curvedSource`; the identity reads x; the result is clamped to 0 .. 1. Nothing is copied. `ScalarCurve::at` equals the engine bit for bit (test).
- x is the key / velocity number over 127 (the engine's scale). The X field shows 0 to 127, Y 0 to 100 %, CURVE -20 to 20 in steps of 0.5.
- GRID X, GRID Y, SNAP are view settings of the editor (default 4, 4, off), not stored anywhere (a curve has no grid field in the content).

## State and owner calls
`setSource (Source::Velocity | Note)`, `setCurve (pts, n)` (not while a finger is down; the owner skips it during capture, while edits or commits are pending and for 600 ms after a write), `setLegato`, `setGlide ("120 ms")` (read-only chip, only drawn with LEGATO on, the time is `master.portamento.time`), `setUsedBy (UsedBy)` (rows: destination, percent, polarity, AUX tag, bypass; `total` counts all, the list shows 4 and "+ n more"; empty: "NOT ROUTED: tap TARGETS to add").

## Touch
| Gesture | Result |
|---|---|
| drag a handle (44 px target) | moves the point (the finger keeps its offset), x clamped between the neighbours, SNAP to the grid; `Index { kEdit }`, at the end `kEditEnd` |
| tap on the empty graph | adds a point ON the curve at that x (x snapped with SNAP), selects it; `kEditEnd`; refused at 64 points or within the gap of a point |
| vertical drag on the empty graph | bends the segment under the finger so that its middle reaches the finger's height (`lfo::powerForMid`); a flat segment cannot be bent |
| long press (500 ms) on a middle point | deletes it (never an end, never below 2 points) |
| tap on a handle | selects it (`kSelect`) |

`ScalarCurveEditor::apply (Change)` turns a change of any part into a `ScalarCurveEvent` { Curve (final?), Legato (value), Targets }. Buttons: INIT (identity), UNDO (16 steps, one gesture = one step), DELETE POINT; a number field edit is one undo step.

## Q groups
Q1 EDIT [POINT, X, Y, CURVE], Q2 [LEGATO, GRID X, GRID Y, SNAP] (`groups[]`, `qMember (g, slot)`, `ScalarCurveUi::qTargets (g, t)`): POINT, X, Y, CURVE, GRID X, GRID Y, SNAP are virtual targets 0 to 6, each over its whole range (POINT: the points the curve has, for the dial of its number menu too) (`virtualValue` / `applyVirtual` / `updateVirtuals`), LEGATO is the parameter.

POINT reads `3 / 8` and stands between two steppers, which the LFO shape editor has too: `actionbutton::kPointPrevious` / `kPointNext` (`nativeStepPoint`, one tap = one point). `ignored::PointPrevious` / `PointNext` dim a stepper at the end of the curve. With no or several LFO points selected, the next one selects point 1.

## Geometry
The window is 8 60 956 452 of the tab. GLIDE and USED BY stand in the side column, POINT and GRID under the window, one Q group each.

`scurve::axisValue` labels VELO at 0, 32, 64, 96, 127 and NOTE at keys 0, 36, 60, 84, 127 (`scurve::keyName` gives C-2, C1, C3, C5, G8). The line uses `src[2]` for velocity and `src[3]` for note. Handles have a 10 px radius. Custom curves show a faint identity diagonal without glow.

## Writes
`ScalarCurveUi`: curve edits go to `IInstanceView::setScalarCurve` at most every 90 ms during a gesture and at its end; LEGATO through `writePlain`; TARGETS sets `targetsRequested` (a request to the page owner, the existing `ModTargetsPage`, no host tab change). Nothing else is written (`master.velocity_track` stays on the Master page).

## Files and references
Host test hooks live in `shell-mpc/overlay/tests/demo_common.h`.
