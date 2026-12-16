# TODO

## URGENT: GTS6 3D build is poor quality — fix on the owner's go

Owner verdict on the first 3D build (a47f2e6, 35,688 B), seen in the VM:
"this is shit, I need fps not like this, I cant even see the player, guns or
anything, least quality thing u have shipped so far". **Not to be worked on
until the owner says so.**

1. **Frame rate is unusable.** The software rasteriser is scalar per-pixel
   edge-function tri_fill with no culling and the world is drawn as ~500 ground
   quads + boxes every frame. Needs, in order: backface culling, a tighter
   view radius / LOD, (optionally) drawing the far ground as a few big quads or
   one textured plane instead of per-tile polys, an early-z / bounding-box
   reject, skipping off-screen polys before transform, and probably a quarter of
   the triangles per frame. Measure fps somewhere (frame time print) so it is a
   number, not a feeling.
2. **The player is not visible.** The chase camera is too far / too high and
   the car is small in the centre-bottom — the player does not read on screen.
   Needs a much closer camera (or an angled top-down that keeps the car big and
   clear), a visible arrow/outline, and probably a different default camera.
3. **No visible weapons / guns.** Weapons exist only in the HUD text; there is
   no gun model in the player's hand, no muzzle or tracer visibly tied to a
   gun, nothing that reads as "this is a gun". Add a hand-held gun box / on-foot
   or car-mounted gun model, muzzle flash, and make the projectile visible.
4. Overall the least-quality thing shipped so far: the flat colours + fog +
   crude boxes do not read as a game. Revisit the art direction (palette,
   contrast between road and ground, building detail), once the three issues
   above are fixed.

Keep the 2D build as reference: branch gts6-2d (tag gts6-2d-33k).

Planned work, in rough order. Nothing here is a promise of size or time —
each item says what "done" looks like.

## Browser: JavaScript + basics so it is usable without Chromium

The OS browser (src/client/apps/web.c) has HTTP/TLS 1.3, CSS layout, images and
links, but no JavaScript — so page menus, login buttons, search boxes that
work via script, and almost any modern page's navigation are dead. It has to be
useful for everyday browsing without installing the Chromium package.

- a small JavaScript engine/interpreter (own code, no libc deps beyond what we
  have): expressions, statements, functions, objects/arrays, strings, numbers,
  `document.getElementById`/`querySelector`, `textContent`/`innerHTML` (or a
  subset), `addEventListener`, `window.location`, `fetch`/XHR basic, timers,
  forms/validation, `console.log`.
- DOM events from clicks and typing forwarded into JS handlers.
- basic form submission and validation without JS too (a form POST should
  work from plain HTML).
- cookies/storage and redirects the pages rely on.
- say in the browser UI when a page needs JS it could not run.
- note from a real use: typing a search into Google redirects to "you need
  JavaScript" because google.com is a JS app. Two answers, do both: the JS
  item above, and a search-from-the-address-bar that does not need JS at all
  (not possible with google.com; a plain-HTML search endpoint exists, e.g.
  DuckDuckGo's html endpoint, which returns a normal GET-able results page).

This is a large item: decide scope (a minimal ES5-ish interpreter, no JIT) and
aim for "basic sites work: search, login, navigation", not "runs every SPA".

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

## Major: platform to be a shippable OS (drivers, boot, setup, compat)

Called out by the owner as major parts still missing before this is a
shippable operating system, not a demo.

### Driver support (basic -> advanced)

The default `--hw` variant already carries more modules, but real machines need
breadth, firmware and testing on actual hardware:

- **GPU / display**: DRM/KMS drivers (i915/i965, amdgpu/radeon, nouveau, vmwgfx,
  virtio-gpu, simpledrm) and switching the compositor from `/dev/fb0` to KMS
  dumb buffers so modesetting and laptops work; multi-monitor + hotplug.
- **Wi-Fi / Bluetooth**: per-chipset drivers (iwlwifi, ath9k/ath10k, rtw88/89,
  mt76, brcmfmac) AND the firmware files packaged (2.6.x firmware blobs are not
  in the image today); a NetworkManager-like connection manager (scan, WPA2/3,
  saved networks, DHCP).
- **Ethernet**: e1000e, igb, igc, r8169, Realtek, virtio-net.
- **Storage**: NVMe, AHCI, USB mass storage, SD card readers, exFAT/NTFS (FUSE)
  and F2FS support for the data disk.
- **Input**: touchpads (synaptics/i2c-hid), USB/Bluetooth HID, touchscreens,
  keyboard layouts/locales (XKB-ish map), hotplug.
- **Audio**: HDA codecs beyond the QEMU model, USB audio, internal speakers/mic,
  volume/mute, a sound settings panel.
- **Power / thermal**: laptop battery + AC reporting, suspend/resume,
  brightness keys, CPU frequency scaling (cpufreq), thermal throttling.
- **Cameras / printers / scanners**: UVC webcam path is staged for `--hw`; add
  a camera app + mic capture; CUPS/IPP printer discovery.
- A device-manager UI: what is recognised, what is missing firmware, with the
  firmware name shown.

### Proper bootloader

Today the image boots by handing the kernel + initramfs straight to the
firmware/bootloader (QEMU `-kernel -initrd`, ISO via syslinux). A proper
bootloader is needed:

- **BIOS + UEFI** boot for both the live image and an installed system;
  Secure Boot path if possible.
- a boot **menu** (live, install, recovery/`safe`, previous version).
- kernel command line management, boots from a real root filesystem (not only
  the initramfs), initrd -> root switch (`root=`, `switch_root`).
- the system installed to disk by an installer, bootable without the USB/ISO.
- an update mechanism that writes a new kernel/initramfs and adds a boot entry
  (with rollback to the previous one).

### Setup screen on first boot (out-of-box setup / installer)

A proper setup application that runs the first time the OS is installed:

- language + keyboard layout, time/zone/clock, theme choice,
- user name + password (replacing the default `mystic`),
- disk setup: erase/full install, optional encryption (depends on an own kernel
  with XTS/CBC, see below), data disk format choice,
- network: Wi-Fi list + password, or wired DHCP,
- finishing: a short tour, then restart into the normal desktop.
- an installer from the live image (partition, copy, install bootloader),
  and a way to re-run setup from Settings.
- "try without installing" path.

### Notification management

Notifications exist (toast + history in notifications.c) but need to be
manageable: a notification centre with history, per-app controls, do-not-
disturb / quiet hours, clear all, actions, priority, a settings page, and a
key in the panel.

### Linux compatibility layer

Make the OS able to run unmodified Linux binaries (this is what Wine and most
third-party userland needs):

- dynamic ELF loading (the loader today is for our static musl apps): build a
  glibc-compatible loader path, `/lib64/ld-linux-x86-64.so.2`, `/lib`, `/usr/lib`
  layout, `LD_LIBRARY_PATH`, `DT_RUNPATH`, symbol versioning quirks.
- syscall coverage in the kernel is mostly the Alpine kernel's; what is missing
  is the userspace contract: `/etc/passwd`/NSS-ish minimal, `/proc`, `/sys`,
  `/dev` completeness, `binfmt_script`, `binfmt_misc`, locales, timezone data,
  CA certs, `xdg-*` paths.
- a proper `/usr` with `/bin`/`sbin` plus 32-bit (IA32) userland, for Wine/WOW64.
- a chroot/container launcher so an unmodified Linux rootfs can run under the
  sandbox (used by Wine and by third-party apps).
- test corpus: run real glibc binaries (busybox-glibc, curl, a game) to prove it.

### Wine

- full Wine + its dependencies (needs the 32-bit compat layer above: Wine's
  `wine32` uses IA32; kernel has `CONFIG_IA32_EMULATION=y`), packaged as a
  bundle (2 GB class, installable, never in the image).
- `winecfg`/prefix setup, a file-association for `.exe`, a launcher tile
  ("Run a Windows program"), Windows app test corpus (a few simple Win32 apps
  and maybe an old game).
- depends on everything above: dynamic loader, /usr layout, 32-bit, userland
  contract.

### Also needed for "shippable", not yet on the list

- OS self-update (atomic, with rollback), update settings, changelog view.
- Encryption (blocked on own kernel with XTS/CBC; see ENCRYPTION.md).
- Power management (suspend/hibernate, shutdown/restart animation), multi-user
  login.
- Localization (fonts for more scripts, CJK coverage), accessibility settings.
- A system-wide file manager path for removable drives, mount/umount UI.
- Crash reporting / recovery shell.
