# Visual effects

The **Effects** page previews and edits visual effects scripts in real-time 3D
and lets you switch seamlessly between an interactive **Node Graph**, a
multi-stage **Timeline** and the live **Script** text. It covers Doom 3
`.fx` and `.prt` declarations, Quake 4 BSE (`effects/*.fx`), Raven idTech 3
`.efx` (Jedi Knight II, Jedi Academy / OpenJK, Soldier of Fortune II, Elite
Force), Call of Duty `.efx`, and later idTech 3 `.particle` systems
(Tremulous, Unvanquished).

> [!NOTE]
> **Status: Partial.** Real-time 3D GPU playback, the stage timeline, node-graph
> and script editing, cross-system conversion and the `fx` command-line tools
> have automated tests on generated scripts and packages, but have not yet been
> proven against full retail game archives.

## Open or create an effect

Choose **Effects** on the mode rail, or press <kbd>Ctrl</kbd>+<kbd>Alt</kbd>+<kbd>E</kbd>:

- **Built-in Showcase & Templates** appear immediately in the **Effects
  Library** on the left so you can preview and experiment in 3D before opening
  any game package.
- **New Effect** starts a fresh effect from a Doom 3 FX, Doom 3 Particle,
  Quake 4 BSE, Raven EFX, Call of Duty EFX or idTech 3 Particle template.
- **Open Script** (or dropping a `.fx`, `.efx`, `.particle` or `particles/*.prt`
  file onto the window) opens a loose script.
- When a package or folder package is open, **Effects Library** automatically
  scans its scripts over any configured base packages; base effects appear
  read-only and offer **Override in Package**.

## Real-time 3D playback

The 3D viewport runs on SlopStudio's GPU renderer (Vulkan or OpenGL) on a
background lane so playback never blocks editing:

- **Orbit**: drag with the left mouse button (or use arrow keys when focused).
- **Pan**: hold <kbd>Shift</kbd> and drag, drag with the middle mouse button, or
  press <kbd>Shift</kbd>+arrow keys when focused.
- **Zoom**: scroll the mouse wheel (or press <kbd>+</kbd> / <kbd>-</kbd>).
- **Reset camera**: double-click the viewport or press <kbd>R</kbd>,
  <kbd>Home</kbd> or <kbd>0</kbd>.
- **Play / Pause** (<kbd>Space</kbd>), **Step** (<kbd>,</kbd> and
  <kbd>.</kbd> step a tenth of a second), **Restart**, **Loop** and the
  **Speed** selector (`0.25×` to `2×`) control playback. When **Reduce motion**
  is enabled in Accessibility settings, effects do not auto-play and camera
  shake is suppressed.
- **Emitter motion** moves the emitter along **Stationary Origin**, **Projectile
  Flight**, **Orbital Sweep** or **Bouncing Arc** so you can inspect trails,
  velocity tails and locked-vs-world particles in motion.
- **Stage backdrop** switches between **Studio Grid Floor**, **Floor + Impact
  Wall**, **Scale Pedestal** and **Dark Void**; active dynamic lights illuminate
  the floor, wall and 3D debris in real time.
- **Bounds & Gizmos** draws 3D bounding boxes, dynamic light radius rings and
  sound trigger ripples. **Export** writes the current 3D frame or a
  multi-frame animation contact sheet to PNG.

## Interactive timeline

Below the 3D viewport, the **Timeline** lists every stage's start delay and
duration across the effect cycle:

- Click or drag the ruler to scrub to any exact moment in 3D.
- Click a stage bar to select it in the **Node Graph** and **Properties**.
- Drag a bar horizontally to shift its **delay**, or drag its right handle to
  adjust its **duration** in real time.
- Click **S** to solo a single stage in 3D, or **M** to mute it.

## Node graph and script editing

Both editors operate on one script text:

- **Node Graph** displays **Appearance**, **Emission & Shape**, **Motion &
  Physics**, **Size Curve** (with inline curve preview), **Colour & Alpha**
  (with inline RGBA gradient ramp) and **Event** modules wired into each
  **Stage** node and into the **Effect Output** node. Right-click or click
  **Add Stage** to insert particles, oriented shockwave rings, velocity tails,
  energy beams, motion trails, 3D cylinders, branching electricity arcs, dynamic
  lights, surface decals, 3D models/debris, sound cues, camera shakes, screen
  flashes or sub-effects.
- **Properties** edits every parameter of the selected node live, including
  clickable colour pickers and **Open in Materials Studio** handoffs.
- **Script** provides syntax-highlighted editing, **Format**, **Convert System**
  (to translate effects between Doom 3 FX/PRT, Quake 4 BSE, Raven EFX, CoD EFX
  and idTech 3 Particle syntax), **Save / Stage** and **Open in Code**.
- **Assets** lists every referenced material, model, sound and sub-effect with
  package resolution status, and **Problems** lists live diagnostics.
