# TODO

Planned work, in rough order. Nothing here is a promise of size or time —
each item says what "done" looks like.

## 0. Title-bar controls work for every app

The three buttons on every window — close, minimise, **fullscreen/windowed
toggle** — must work properly for every app: in-desktop apps and every client
bundle (including games). Plus dragging the title bar, resizing from all edges,
and a correct restore of the previous windowed geometry when leaving fullscreen.
`fullscreen = yes` in a bundle manifest should open the window at screen size by
default. Verify per app; a button that does nothing on one app is a bug.

## 1. Full native 3D stack, then GTA redone in 3D

The GTA clone was built top-down 2D (GTA 1/2 style). The intended target is a
**native 3D** stack in the OS and a 3D GTA-style game on top of it.

- **3D renderer in the OS** (software only — no GPU exists here, framebuffer
  target): camera with perspective projection, near/far clipping, z-buffer,
  flat-shaded (and maybe textured) triangles/quads, line drawing, backface
  culling, a small matrix vector library — as a library any app can link
  (and the SDK exposes). Must stay fast enough on old CPUs (integer or
  fixed-point where it matters; no libm: own sin/cos/sqrt).
- **3D GTA (Grand Theft Simple 6 redo)**: third-person / angled top-down 3D
  camera, 3D cars (boxy low-poly with wheels), 3D city blocks/buildings with
  roofs, peds, soft-body dents still visible, 6-star units in 3D (helicopter,
  mech, jets), same story/missions/wanted system. Everything the 2D build had,
  in 3D, on the native stack.
- Decide budget then; it will be larger than the 2D version — that is fine.

## 2. GTS6: saved map + polish  (after the size pass)

Grand Theft Simple 6 is playable; the size pass is working toward the 20 KB
target (a target, not a ceiling).

- **Saved map** — `/root/city.sav` in the game's appdata: the city seed plus a
  diff per explored chunk (broken walls, rubble tiles, looted pickups) and the
  story state (mission, cash). Atomic write (temp + rename) when leaving a chunk
  or every few seconds. Unmodified chunks are never stored: the seed regenerates
  them, the diff replays what changed. Explored areas and destruction survive a
  reboot.
- Verify by booting: break a wall, reboot, the hole is still there.

## 3. Black Hole wallpaper — make it a real black hole

**Status: waiting for the GTS6 work to finish. Do not start before that.**

Today the Black Hole procedural wallpaper reads as a stylised spiral: it is
visibly *choppy* (animation is not smooth) and the physics is not a black hole's.
Goal: an image that makes people stop and look, while staying cheap enough to
run as a wallpaper on old hardware.

What "a real black hole" means, visually:

- a perfectly black **shadow** (photon capture region, ~2.6 M for a
  Schwarzschild hole as seen from afar) with a razor-thin **photon ring** on its
  edge: the bright thin ring where light orbits before escaping;
- a thin **accretion disk** in the equatorial plane, and **gravitational
  lensing**: the far side of the disk bends up over the top and under the bottom
  of the shadow (the Interstellar look — two arcs hugging the shadow), because
  light from behind the disk is bent around the hole;
- **Doppler beaming** — the side of the disk moving toward the viewer is much
  brighter and bluer, the receding side dimmer and redder;
- a smooth, steady rotation of the disk (smooth motion, not choppy: frame pacing
  and per-frame cost matter here), subtle turbulence in the disk so it doesn't
  read as a printed spiral.

Per-theme variation — the hole keeps its silhouette and the "Black Hole" name,
but looks slightly different per theme so it sits in each palette:

- colour of the disk and glow (Eclipse violet/cyan; others warmer/cooler),
- slight change in disk tilt / edge-on angle and rotation speed,
- photon-ring brightness and glow radius by theme.
Do not change the composition: black shadow centre, thin ring, accretion disk —
that is the identity.

Performance — a wallpaper must be near-free:

- precompute everything that does not change per frame (the radial profile,
  the lensing lookup, the disk texture band) once per theme, into a cache;
- per frame, only rotate/offset the cached disk texture and blend — no
  per-pixel tracing on the CPU each frame;
- keep it smooth (steady frame intervals) at the desktop's refresh; measure and
  state the per-frame cost; the desktop must still idle when the wallpaper is
  static (the current wp_* idle rules start black hole at index 4).

## 4. Smaller things already noted

- **v9 release** after GTS6 + saved map: new ISO with the current tree (TLS 1.3,
  GTS6, etc).
- Audit residuals still open: S3–S8 sandbox notes, remaining doc claims.
- Chromium box-glyph bug: Cyrillic/Devanagari render as boxes in Chromium (its
  closure ships its own fontconfig config; image fonts don't reach it).
- Parked, unverified: the input-layer rewrite on branch `audit-sweep`.
