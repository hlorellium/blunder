# Editing and inspecting models

Run `tools/model-studio.sh` from the checkout. This builds and opens `build/Model Studio.app`.
The development bundle reads the checkout beside its build folder. Leave it there. It needs Apple's
command line tools and Python 3. It runs without Blood, microphone access or a practice profile.

## Compare a grip with a photo

1. Choose guitar or concert ukulele, then **Fretting hand**. Select the starting chord and move the
   slider to the left endpoint. Easy versions have their own entries.
2. Open **Reference…** to put a photo beside the render. **Rotate 180°** puts the nut on the right.
   Drag to orbit, scroll to zoom, Shift-drag to pan. **Reset view** restores the starting camera.
3. **Illustrated** uses the lesson shader and time of day. **Studio light** uses a neutral background
   and roughness-dependent highlights. **Base colour** shows material assignments. **Normals** encodes
   the camera-space surface direction used by the shader.
4. Use **Skeleton** to see the joint chains and the nearest angular limit. The finger colours run
   cyan, mint, orange and pink from index to little finger. The thumb is yellow. Red dots indicate
   flexion angles within two degrees of a limit. **Collisions** shows the projected bone cores.
   Overlap in this projection can occur at different depths. **Contacts** shows the label anchors.
5. Choose the destination chord and scrub or press **Play**. The status shows whether the grip
   used a reference, a general solve, a cut or the marker fallback. Finger taper previews a change
   to the skin only. The centre is the production value.

## Edit a pose

At either endpoint **Copy pose** puts a JSON object on the clipboard. Merge its entry under
`guitar.poses` or `concert.poses` in [models.json](../assets/models.json). Save and press **Reload assets**.
Reload recompiles the catalog, rebuilds the preview and reloads the shader. It preserves the camera.
Rebuild the studio after changing native code. Restart it after replacing the baked hand.

A key like `002210 002310` encodes frets and finger numbers in physical string order.
Muted and open strings without fingers share the same key. The current preset format covers frets 0–9.
The wrist starts with XYZ centimetres followed by a rotation vector in degrees. Each finger has
spread, base, middle and tip angles. The thumb has spread, swing, twist, base and tip angles.
The final angle cups the palm. These are local to the current WebXR skeleton.

The four initial reference poses are hand-tuned starting points for guitar Am and D and ukulele
Am and C. The solver refits the fingertips to their actual contacts before checking the pose.
When a preset fails, the general solver tries multiple starting positions. An unreachable grip
shows markers only. If the path fails between valid grips, the renderer can cut to a valid endpoint.
The collision model approximates soft fingers with narrower bone cores. It cannot certify every
possible human pose or rule out every surface intersection.

## Edit shapes and materials

The catalog stores one side of each body's outline as cubic Bézier segments. Each segment contains
two control points and the end point as XY pairs. Begin at (35, 0), finish at (87, 0). The builder
mirrors the curve, scales it by `size` and aligns the neck joint. The coordinates are shared with
the rosette and sound hole. [instrument_layout.h](../native/instrument_layout.h) owns the string
count, scale, nut, fret and bridge measurements. Both tools use [model_kit.h](../native/model_kit.h)
to construct the instrument, strings and arm.

Each named material stores a six-digit RGB colour and a roughness from zero to one. The lesson
shader adds painted shadows, grain, lines and time-dependent colours. The studio's neutral lighting
uses roughness. The material slots correspond to the IDs in [materials.h](../native/materials.h).

## Export a hand motion

Choose two chords on guitar or concert ukulele. Select **File → Export Hand Motion…** (⌘E) and
save a `.glb` file. The export samples a two-second chord change at 30 Hz, including both endpoints.
It stops if the solver needs to cut between poses or cannot place the hand at a sample.
The selected finger taper is included. The file contains the left hand, a 25-joint skeleton,
13 morph targets for finger taper and flexion, one animation, and the original hand licence.

Use **Load GLB…** to reopen the motion. Toggle **Instrument** to see it against the matching neck
and string stops. Model Studio reconstructs the instrument and sleeve from the checkout using
the clip's optional `extras.blunder` data. Other viewers get the animated hand alone. The export
uses standard linear blend skinning. The lesson renderer uses dual quaternions, so the surfaces
can differ around bent joints. The app's painted fingernails and creases use its own UV shader.

## Inspect another model

**Load GLB…** opens the default scene of a local GLB 2.0 file. Choose **Rest pose** or a named
clip under **Animation**. Drag the time slider to seek, or use **Play** to move back and forth.
**Skeleton** connects joints to their nearest joint ancestors. A flat rig shows separate dots.
Choose a shape in **Use authored weights** and drag the lower slider to override that one target
from zero to one. Return to **Use authored weights** to restore the file's animation and defaults.
Use **Studio light** to inspect an unfamiliar asset without the illustrated lighting.

The compiler reads embedded, dense triangle geometry with float positions and optional unsigned
indices. Material names select the catalog palette. Unknown names use lacquer. Normals are rebuilt
from triangles, so split vertices along sharp edges. The preview supports up to four influences
per vertex, inverse bind matrices, position morphs, node transforms, and LINEAR or STEP tracks
for translation, rotation, scale and weights. Sparse accessors, cubic spline animation, texture
maps and required extensions are outside this importer.

[rig.py](../assets/rig.py) checks the source buffers and orders nodes parent first.
[rig_asset.h](../native/rig_asset.h) samples the local transforms, applies morphs before skinning
and converts metres to centimetres. [imported_mesh.h](../native/imported_mesh.h) shares the mesh
renderer between static and animated parts. Imported animations are for inspection. The lesson
solver enforces joint limits and string contacts using the known WebXR hand. It cannot certify
an external clip or automatically retarget chords to an arbitrary skeleton.

## Add a rigid accessory to the app

Put its GLB under `assets/` and set `accessory` on the instrument to its relative filename. The
mesh is added in neck coordinates. Place the nut at the origin with X toward the bridge, Y toward
the treble strings and Z out of the fingerboard. The compiler bakes the glTF node transforms and
converts metres to centimetres. The shipped hand uses `python3 hand/bake.py hand/left.glb native/hand.bin`
with the known 25-joint WebXR ordering. Models are compiled locally. Only add assets you have rights
to distribute.

## Repeatable checks

```sh
tools/check-models.sh
tools/model-studio.sh --build
studio="build/Model Studio.app/Contents/MacOS/ModelStudio"
"$studio" -chord Am -flip YES -shot "$PWD/build/studio/am.png"
"$studio" -uke YES -chord C -to Am -phase 0.5 -mode 1 -bones YES -contacts YES -shot "$PWD/build/studio/change.png"
"$studio" -view 2 -shot "$PWD/build/studio/guitar.png"
"$studio" -chord Am -to D -exportGLB "$PWD/build/studio/guitar-am-d.glb"
"$studio" -uke YES -chord C -to Am -exportGLB "$PWD/build/studio/uke-c-am.glb"
"$studio" -mesh "$PWD/build/studio/guitar-am-d.glb" -phase 0.5 -flip YES -bones YES -shot "$PWD/build/studio/rig.png"
```

The shot flag exports the viewport and overlays and closes the viewer. Modes 0–3 and views 0–4
follow the order of the menus. On import, `-clip 0` selects rest and `-clip 1` the first animation.
Use `-shape 1 -weight 0.5` to override the first target and `-neck NO` to hide the instrument. The shots require a logged-in Mac with a visible window.
The headless checks cover the compiler, the baked hand, SceneKit bounds, fingertip placement,
deliberately invalid grips, all full and easy shapes, and 19 intermediate frames between each
consecutive pair in each book. They also export and reimport two chord changes, comparing the
joint positions, orientations and string stops to the solver at every keyframe. Run `./make-app.sh` to package the current catalog into Blunder.

## The browser's copy

`sh web/build.sh` exports the models again when something in `native/` or `assets/` is newer, so a change made here shows there too.
To open the guitar in Blender or another 3D tool, take `build/models/web/guitar.glb`. It is written from the code and the
catalog and never read back, so changes belong in those. After changing a pose or the hand's solver, also run
`sh web/hand/build.sh bake`.
