# Jorvik Viewer

<img src="indra/newview/icons/jorvik-icon-source.png" width="96" alt="Jorvik Viewer">

A viewer for **OpenSim** grids and Second Life, by Xuruh. Jorvik is based on
[Slipstream Viewer](https://git.slipstreamviewer.org/sky_line/Slipstream), which is itself a fork of
Alchemy Viewer and Linden Lab's viewer. It keeps Slipstream's Vulkan renderer and adds
OpenSim and hypergrid support, plus an Alchemy-style dark look.

> **Status:** alpha. Linux x86_64 and Windows x64. Please report problems on the
> [issue tracker](https://github.com/jorvikapp/jorvik-viewer/issues).

> This software is not provided or supported by Linden Lab, the makers of Second Life, or by the
> Slipstream or Alchemy projects.

## What Jorvik adds

**OpenSim support**
- **Avatar appearance:** on grids without a server-side baking service, Jorvik sends your outfit
  as soon as it loads, so other people see you dressed instead of as a cloud. You see your own
  outfit straight away too.
- **Outfits and inventory:** grids that don't support the newer inventory system get the
  older-style messages instead, so wearing and changing outfits works.
- **Profiles and other avatars:** profiles load on grids without the newer profile service, and
  other avatars' bakes are fetched as ordinary textures where needed.
- **Textures** that a grid fails to deliver the first time are requested again.
- Grids that don't send account benefits get sensible defaults.

**Hypergrid and stability**
- Fixed a crash when visiting regions larger than 256 m (var-regions) over the hypergrid.
- Fixed a minimap crash when entering a neighbouring region.

**Look and usability**
- An Alchemy-style dark theme, recreated from Linden Lab's openly licensed skin images (see
  `indra/newview/skins/default/textures/JORVIK_SKIN_PROVENANCE.md`).
- Classic bitmap icons by default.
- Fixed buttons and settings tabs glowing too brightly on hover with the Vulkan renderer.
- Name tags say why an avatar is grey: **Over complexity limit (N)** or **Over render time limit**.

**Privacy**
- Slipstream's auto-updater, bug-report and telemetry addresses are blanked, so Jorvik
  doesn't contact Slipstream's servers while you use it.

## Inherited from Slipstream

- **Vulkan renderer** that keeps the scene on the GPU: compute culling, multi-draw indirect,
  bindless materials, clustered lighting and GPU skinning. This makes busy places like clubs and
  crowds much smoother than in older OpenGL viewers.
- **Hardware ray-traced shadows** on RTX 20-series / RX 6000 and newer, plus cascaded shadow maps.
- **VR (beta)** through OpenXR: see [doc/vr.md](doc/vr.md) and
  [doc/vr_body_tracking.md](doc/vr_body_tracking.md).
- Photo Studio, pie menus, a third-person shooter camera, area search, an LSL preprocessor and
  **Import from Another Viewer** for your old settings.

## Requirements

- **Linux:** x86_64, glibc 2.38 or newer, an x86-64-v2 CPU.
- **Windows:** Windows 10 or 11, x64.
- **GPU:** a Vulkan 1.3 driver: NVIDIA GTX 750 / 900 series or newer, AMD RX 400 series or newer
  (any GCN Radeon on Linux), or Intel HD/UHD 500 / 600 series or newer.
- Ray-traced shadows need `VK_KHR_ray_query` (NVIDIA RTX 20-series+, AMD RX 6000+). Without it,
  everything else still works.

## Download

Builds are on the [releases page](https://github.com/jorvikapp/jorvik-viewer/releases), with
SHA-256 checksums.

- **Windows:** run `Jorvik_Viewer_<version>_Setup.exe` (installs for your user only, no admin
  prompt), or unzip `Jorvik_Viewer_<version>_win64.zip` and run `JorvikViewer.exe`.
- **Linux:** unpack `Jorvik_Viewer_<version>_x86_64.tar.gz` and run `./jorvik-viewer`.

Settings live in `~/.jorvikviewer` on Linux and `%APPDATA%\JorvikViewer` on Windows, so Jorvik
doesn't touch Slipstream's or Alchemy's settings.

## Building

Jorvik builds on Linux. The Windows version is cross-compiled from Linux with clang-cl and
[xwin](https://github.com/Jake-Shadle/xwin).

```sh
make            # venv + dependencies + configure + build + package
make run        # launch the packaged viewer
make windows    # cross-build the Windows x64 package (needs clang/lld/llvm, xwin, 7z; nsis for Setup.exe)
make help       # every target and override
```

The system packages a Linux build needs are listed at the top of the `Makefile`. The Windows
prerequisites are listed at the top of `scripts/wincross/build.sh`. The first build downloads
about 1 GB of prebuilt third-party libraries.

Pushing a tag like `v1.7.0-alpha.1` runs the GitHub Actions workflow in
`.github/workflows/build.yml`, which builds both platforms and publishes a release.

## Credits and license

Jorvik Viewer is by **Xuruh**, and is built on:

- [Slipstream Viewer](https://git.slipstreamviewer.org/sky_line/Slipstream) by Sky Line, Copyright (C) 2026
  Bluefast Studios: the Vulkan renderer and most of the viewer.
- [Alchemy Viewer](https://github.com/AlchemyViewer/Alchemy): the base Slipstream forked from, and
  the colour scheme Jorvik's look follows.
- [Linden Lab's Second Life viewer](https://github.com/secondlife/viewer), including RLVa.
- [Firestorm Viewer](https://www.firestormviewer.org/) (The Phoenix Firestorm Project, Inc. and
  contributors): OpenSim avatar baking approach, area search, teleport history, LSL preprocessor,
  pie menus and more. The LSL preprocessor is Copyright (c) 2010 Modular Systems (BSD license; see
  `indra/newview/licenses-*.txt`).
- [Black Dragon Viewer](https://github.com/NiranV/Black-Dragon-Viewer) by NiranV Dean: camera tools
  and depth of field focus modes.

Original copyright headers are kept in the ported files. Source is licensed under the LGPL 2.1; see
`doc/LICENSE-source.txt` and `doc/LGPL-license.txt`. Second Life and related marks belong to Linden
Research, Inc. Jorvik is not affiliated with or endorsed by Linden Lab.
