# SynthyBoy Skin Studio — Flutter Desktop

Development checkout application. macOS, Windows and Linux use one Flutter
source tree. The MPC compiler, component catalogue, parameter table and
validation remain in the existing Python bridge; the editor does not implement
another skin format.

## Run from a trusted checkout

Prerequisites: supported stable Flutter SDK and desktop toolchain for the
target OS; Python with Pillow and jsonschema (the same dependencies as the
skin validator). From this folder:

```sh
python3 bootstrap.py
flutter analyze
flutter test
flutter run -d macos
```

On Windows use `python bootstrap.py` and `flutter run -d windows`; Linux uses
`flutter run -d linux`. Bootstrap generates desktop runner directories with
the installed Flutter SDK without replacing authored files. Pass `--flutter`
to select an SDK or `--offline` for cached pub dependencies. The macOS
development runner disables App Sandbox to access the trusted checkout and
Python subprocess; signed standalone distribution and release entitlements
are not implemented.

The bridge is located by searching ancestors of the working directory and
executable for the checkout's util/skine_editor/skin_bridge.py. If necessary,
set SYNTHYBOY_SKIN_BRIDGE to its absolute path and SYNTHYBOY_PYTHON to the
trusted Python executable. Neither may be supplied by an imported skin.
Routine use currently needs the checkout and its Python dependencies; the
future release bundle will include these.

## Workspace

Open a directory containing native TUI.json/Q-Links.json or modular layout.json.
Pages, layer inspection and the approved catalogue appear at left; the centre
shows the static artboard with zoom, pan, selection and conditional-layer
toggle; the inspector shows bounds, source, handles and Q-Link map. Existing
assets and filmstrip first frames are used where supported. The view is approximate: offline live preview supports normalized values and
known gates, but not host font parity, DSP or GPU overlay runtime.

Editable absolute top-level instances can change bounds via the inspector
or the canvas. Edit mode supports pointer movement, a bottom-right resize
handle, Shift-click and layer checkboxes for multiple selection, grid snapping,
arrow-key nudges, alignment and equal spacing. Pan/zoom mode separates
navigation from editing. Gesture drafts are local and commit once on release;
Escape or pointer cancellation discards the draft. Reusable instances in the
Kit tab can be dragged onto the canvas or clicked to clone their existing
definition and bindings. The document factory offers reusable variants from other pages without
recreating definitions. The approved artwork catalogue remains reference-only
for variants without a native instance in the document. Delete and
paint-order changes apply to editable instances only; a locked layer cannot
be crossed. Duplicate bindings are intentional offline edits, not a hardware
compatibility claim.
Each edit publishes a new source snapshot through the bridge. Undo/Redo
checks the original snapshot revision. Generated components remain read-only.
Export offers a source copy retaining its original format or compiled native
MPC skin. Select a parent directory and a new output folder name; the backend
refuses overwrite. The status bar identifies the active snapshot. Export edits
before closing the application; temporary snapshots are retained for recovery
but are not permanent storage. Validation displays schema/semantic diagnostics
and does not authorize hardware installation.

The Inspector edits direct parameter aliases within the same host block,
static label text and shared colour roles; shared definitions show the source
and direct reference count and remain read-only.

One document session per window is implemented. Construction of variants
without an existing document instance, shared definition editing, GPU overlays, multi-document windows and device deployment
are later stages. The app uses isolated subprocess requests at this stage;
the persistent worker and packaged runtimes are later integration work.

Design: [Skin Studio specification](../docs/README.md).

## C++ GPU scene preview

From the repository root, configure the dev preset and build the host target:

```sh
cmake --preset dev
cmake --build --preset dev --target synthyboy_skin_preview
```

The canvas GPU scene preview button (and AI draft graph review) opens OSC,
LFO, ENV and filter component samples using the real C++ scene producer and
CPU reference renderer. Choose graph, theme look and sample value. The current
document palette is forwarded; no plugin state or skin file is changed. The
bridge finds the host executable in the standard build directory or accepts an
explicit trusted `SYNTHYBOY_GPU_PREVIEW` executable path. This is a component
preview, not full-page overlay composition, actual hardware GPU output or live
DSP; only the filter response uses the actual engine computation.

## AI assistant (initial integration)

Open the sparkle icon in the toolbar. Configure separate text and image endpoints
and exact model IDs. Keys are optional and session-only. Text uses OpenAI-compatible
`chat/completions` (e.g. an already-running LM Studio or MLX-compatible server).
Image mode supports OpenAI-compatible `images/generations` returning base64 or
Stable Diffusion WebUI `sdapi/v1/txt2img` with a checkpoint name (server API must be
enabled). Use a server root URL for WebUI, and the API base including `/v1` for
OpenAI-compatible servers. No server, model, or API key is installed automatically.
Only HTTPS or loopback HTTP is accepted. WebUI bearer authentication is optional;
WebUI configurations requiring Basic authentication are not supported yet.

Text requests send the prompt, recent dialogue and selected canonical component/GPU
context; current document reusable instances are opt-in. The model recommends and
discusses designs. Create editable draft sends the selected screen metadata and
requests a structured proposal. The existing editor and validator stage it without
changing the source; compare the two projections, inspect operations and warnings,
then approve or reject. Approval is one undoable snapshot. Generated tabs remain
protected. Pages has New tab and New screen actions for blank editable pages.
Design new screens requests one or more new pages with catalogue-backed native
placements and Q-Link assignments, and previews each before shared approval.
The validator warns if the layout exceeds the proven hardware screen count.
New pages do not receive GPU overlay routing; hardware approval is not implied.
Image candidates are decoded,
pixel-bounded and may be saved as standalone PNGs; not inserted into a skin.
Cancel closes the HTTP connection, not necessarily the provider's underlying job.
ComfyUI workflow integration, secure persistent preferences, streaming, automated
tool calls, budget enforcement and approved asset slots remain planned. No live
provider test or Flutter runtime build has been verified.

The v0.5 palette menu edits, imports and exports canonical role values and
builds generated native artwork into a separate export directory. The
renderer requires reference artwork, preserves the functional fingerprint,
and reports hand-kept images that remain unchanged. Q-Link Editor exposes
all logical slots and bank direction; preview sliders use offline normalized
values, not active MPC Q-Link proxy routing. Palette drafts and layout
changes remain non-installable until the appropriate package and hardware
compatibility checks are satisfied.

## Skin packages

The Packages menu opens verified .skin archives as native or modular editable
workspaces, browses a desktop archive folder, and exports the current document
or regenerated artwork into a native .skin archive. Metadata, schema warnings
and compatibility with the reference binary are shown before import. Modified
layout packages can be stored on the desktop but cannot pass the MPC release
gate. Palette drafts require artwork regeneration. Only one chosen skin is
included in an MPC release; the application does not install or activate skins
on a device. See [delivery](../docs/delivery.md).
