# Third-party components

This project's own code is MIT (see LICENSE); that licence covers the code in
`src/`, `stage/`, `tools/` and the documentation. The image also carries the
components below, with their own licences - nothing in LICENSE grants rights to
them beyond what those licences allow. The bootable image and the
packages it installs contain components from elsewhere. This file lists them so
nobody has to guess what is ours.

## Always in the image

| component | origin | licence |
|---|---|---|
| Linux kernel `6.18.63-0-virt` and its modules | Alpine `linux-virt` | GPL-2.0-only |
| `/bin/busybox`, `/bin/sh` and the core tools | Alpine `minirootfs` v3.24 | GPL-2.0-only |
| musl libc (`/lib/ld-musl-x86_64.so.1`) | Alpine `musl` | MIT |
| `src/stb_truetype.h` | Sean Barrett, vendored | public domain / MIT (dual) |
| Lato | Łukasz Dziedzic | SIL OFL 1.1 |
| JetBrains Mono | JetBrains | SIL OFL 1.1 |
| Noto Sans, Noto Sans Devanagari | Google | SIL OFL 1.1 |

## Installed on demand, never in the image

| package | what it brings | licences |
|---|---|---|
| `vlc` | libVLC 3.0.23, 55 plugins, libavcodec/dav1d/vpx/theora | LGPL-2.1-or-later, GPL-2.0-or-later (per plugin) |
| `engine` | `chromium-headless-shell` 156 and its closure | BSD-3-Clause and others; **no Widevine CDM is shipped or shipped by this project** |
| `chromium` (fetchable with `tools/fetch-chromium.py --id chromium`) | full Chromium for the Ozone path | BSD-3-Clause and others |

Alpine packages are redistributed unmodified inside the tarballs this project
builds; their `PKGINFO` and licence files travel with them. If you redistribute
an image built here, those obligations travel with the image.
