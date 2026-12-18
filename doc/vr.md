# VR (OpenXR)

Slipstream can run in a VR headset through OpenXR (beta). This page covers what you need, how
to start, and the controls and settings. Full-body tracking (trackers, SlimeVR, headset body
tracking, the Open Pony) has its own page: `doc/vr_body_tracking.md`.

## Requirements

- **A GPU that runs Slipstream.** The runtime picks the GPU the headset is on. Stereo (one image
  per eye, the default) needs Vulkan multiview; without it Slipstream renders one view for both
  eyes. A ray-tracing GPU (RTX 20-series / RX 6000 or newer) is recommended for the RT effects,
  but VR also starts without one.
- **An OpenXR runtime**, set as the active one:
  - Windows: SteamVR, the Meta Quest Link app, Virtual Desktop (VDXR) or Windows Mixed Reality.
  - Linux: SteamVR, Monado or WiVRn.
- **The OpenXR loader:**
  - Windows: ships with Slipstream (`openxr_loader.dll`). If VR says the install is
    incomplete, reinstall the viewer.
  - Linux: comes from your distribution (`libopenxr_loader.so.1`): Arch `openxr`, Debian /
    Ubuntu `libopenxr-loader1`, Fedora `openxr-libs`. The .deb recommends it and the Arch
    package lists it as optional; with the tarball, install it yourself.
  - The Flatpak has no VR (see Known limits).

## Starting VR

VR is chosen when the viewer starts; it cannot be switched on after login.

- **Start in VR** on the login screen (classic login panel and the new login card). It restarts
  Slipstream in VR with the same launch options. It is hidden while VR is already running.
- **`--vr`** on the command line: VR for this launch only.
- `SlipstreamVREnabled` (default off): start in VR every launch. Restart to apply.

Before login the headset shows a dark room with a glowing doorway: point at it and pull the
trigger, or walk through it, to log in. If VR cannot start (no runtime, no headset, no loader)
Slipstream starts on the desktop and tells you why. If a VR start crashed within 30 s of
entering the world, the next launch starts on the desktop with a notice (Start in VR / `--vr`
still forces VR). If a session ends or is lost, the desktop continues; restart in VR to go back.

## Controllers

Bindings are suggested for Valve Index, Meta / Oculus Touch and the generic simple controller.
SteamVR can rebind them in its own binding UI. (Vive wands have no suggested binding; whether
SteamVR maps them to one of these is unconfirmed.)

| Input | Action |
| --- | --- |
| Left stick | walk / strafe where you look (or aim a teleport, see Moving and turning) |
| Left stick click (short) | toggle always-run |
| Left stick click, **hold 1 s** | recentre |
| Right stick left / right | turn (snap or smooth) |
| Right stick up / down | jump or fly up / crouch or fly down |
| Right stick click, hold | dictation (see Dictation) |
| Trigger | left click (on the wall: UI; in the world: touch, sit, walk to, build tools). Pulling the other hand's trigger makes it the pointer; the right hand is the default |
| A (Index), A / X (Touch) | right click: the context menu of what you point at |
| Menu button (Index: left B; Touch: left menu) | show / hide the UI wall |
| Right B | fly cam on / off |
| Grip | grab the object the ray is on |

In a scripted vehicle that takes your controls, the left stick drives forward / back, either
stick's X turns, and the right stick Y moves up / down.

## Recentre and eye height

Recentre: hold the left stick click for 1 s, the wrist panel's **Recentre**, **Me > Recenter VR
View** (Alt+Shift+V, shown while VR runs) or the button in Preferences. The way you face becomes
the avatar's facing, where your head is becomes the origin, and your current head height
becomes your reference height for the session. A "reset view" from the SteamVR dashboard does
the same.

`SlipstreamVREyeHeight` (default 1.6 m, 0.5 to 2.5) is your standing eye height: at that real
height your view is at the avatar's eyes; crouching or sitting moves the view down. Set it in
Preferences (**My standing eye height**). A recentre replaces it for the session, and so does
**Body** on the wrist (see `doc/vr_body_tracking.md`).

**Seated use:** there is no separate seated mode. Sit down and recentre: your seated height
becomes the avatar's eye height.

Per avatar (per account) in Preferences: **View height with this avatar**
(`SlipstreamVRViewHeightMode`: at its eyes, at your own height, or the world scaled to the
avatar) and **World size with this avatar** (`SlipstreamVRWorldScale`, 1 = real size).

## The UI wall

The desktop UI on a curved wall in front of you. It is always shown before you are in the world.
In the world, show or hide it with the menu button, the wrist's **Wall** / **Hide wall**, or
**Me > Show UI Wall in VR**. It appears in front of where you face and then stays fixed in the
room.

- **Laser:** the pointer hand's ray is the mouse. Trigger = left click, A / X = right click,
  stick forward / back scrolls. A haptic tick marks moving onto a button. A click on a
  transparent part of the wall goes through to the world.
- **Moving while it is up:** by default the sticks do not move or turn you
  (`SlipstreamVRWallFreezesMovement`, Preferences: "The thumbsticks do not move me while the UI
  wall is shown"). Teleport aiming is off while the wall is up.
- **Keyboard:** an on-screen keyboard appears on the wall while a text field has focus.
- **Size, text and distance** (also on the wrist: **Settings**, then smaller / bigger):

| Setting | Wrist label | Default | Range |
| --- | --- | --- | --- |
| `SlipstreamVRWallAngle` | Wall N° | 110° | 60 to 160 |
| `SlipstreamVRUIScale` | Text N% | 100% | 50% to 200% |
| `SlipstreamVRWallDistance` | Distance N m | 2.5 m | 1 to 5 |

## The wrist panel

On the left controller. Turn the inside of your left wrist toward your face to show it (in the
world only). Use it with the right hand: point the right ray and pull the trigger, or touch the
panel with the right controller's tip. `SlipstreamVRWristScale` sizes it.

Buttons: **Wall**, **Dictate**, **Recentre**, **Fly cam**, **Body** (while a body source has a
body; see `doc/vr_body_tracking.md`), **Mapping** (body mapping). The header's **Settings**
opens a page with Grab on / off, the wall's size / text / distance, and **All settings** (the VR
settings window on the wall). The panel also shows the latest IMs, nearby chat and
notifications: tap one to open it on the wall.

## VR settings

**VR settings** (wrist: **Settings > All settings**) opens on the wall with five tabs: Body,
Hands, View & comfort, Graphics, Interaction. Changes apply at once. The comfort settings are
also in Preferences: **Safety** in the classic preferences (heading "VR safety and comfort"), and
the **VR** section of the new preferences.

## Moving and turning (comfort)

| Setting | Label | Default |
| --- | --- | --- |
| `SlipstreamVRSmoothTurn` | Smooth turning | off (snap turn) |
| `SlipstreamVRSnapTurnDegrees` | Turn step / Snap turn angle | 30° (15 to 90) |
| `SlipstreamVRSmoothTurnSpeed` | Smooth turning speed | 90°/s (20 to 360) |
| `SlipstreamVRComfortVignette` | Comfort vignette | 0.5 (0 off, 1 strongest) |
| `SlipstreamVRTeleportMove` | Teleport with the left stick | off |

The vignette darkens the edges of the view while it moves without your head (stick walking,
flying, fly cam, vehicles, smooth turning). The view fades in when you arrive and goes dark
during a teleport.

**Teleport with the left stick:** push forward to aim an arc along the left controller (blue:
valid, red: not), let go to teleport there, pull back to cancel. Up to 20 m, onto a roughly
flat surface.

## Fly cam

Right B or the wrist's **Fly cam**: the view leaves the avatar, which stays where it is. Left
stick flies where you look, right stick up / down rises and sinks, right stick left / right
still turns. Right B again, the wrist's **Back** or Esc returns you to the avatar.
`SlipstreamVRFlycamFreezePose` (off) makes the avatar hold its pose while you fly.

## Space warp

When the GPU cannot render the world at the headset's refresh rate, space warp renders it at
half rate and reprojects every shown frame per eye (from depth, with motion vectors for moving
things), so head movement stays at the full rate. It never holds a frame back.

- `SlipstreamVRSpaceWarp`: **Auto** (default), **Off**, **Always**. Set it in VR settings >
  Graphics or in Preferences.
- Auto engages when the world's GPU time stays above 95% of the headset's frame time for 0.25 s,
  or the runtime throttles the frames, and lets go after 3 s below 75%.
- While it is on the wrist header shows **Warp** with the rendered / shown rates, and the status
  bar's FPS shows the shown rate.
- It needs stereo: in a mono session it is not available (VR settings > Graphics says so).

## Safety governor

**Protect against low frame rate** (`SlipstreamVRSafetyGovernor`, on; Preferences and VR
settings). When the headset misses frames it lowers costly things in steps (draw distance
first, then mirrors, probes, shadows, render scale and mesh / avatar detail), and restores them
one step at a time once frames are clean again. Your settings are never changed. Turning it off
restores everything at once and shows a warning. Draw distance is held to at most 256 m in
VR even with the governor off.

## Body tracking

`SlipstreamVRBodySource` (VR settings > Body: **Body tracking from**): Auto, Trackers (OpenXR),
SlimeVR, Headset or Estimate. Auto uses SlimeVR while its packets arrive, else the OpenXR
trackers the runtime lists, else the headset's body tracking, else the 3-point estimate.
SlimeVR is read straight from the SlimeVR server over VMC (port `SlipstreamVRBodySlimeVMCPort`,
39539) or VRChat OSC (port `SlipstreamVRBodySlimePort`, 9000), on Windows and Linux, with any
runtime. Setup, calibration and the SlimeVR server settings: `doc/vr_body_tracking.md`.

## Headset audio

While VR runs, world sound and voice play on the headset and voice uses its microphone; when
the session ends they go back. Your settings are not changed. Media (web pages, video) stays on
the system default device.

- Preferences > Sound: **VR headset output** (`SlipstreamVRAudioOutputDevice`), **VR headset
  microphone** (`SlipstreamVRAudioInputDevice`), Automatic by default, and **VR headset gain**
  (`SlipstreamVRAudioGainDb`, +6 dB).
- Automatic finds the headset from the runtime (Windows, where the runtime reports it), SteamVR's
  settings, or known headset device names. On Linux (PulseAudio / PipeWire) it finds the
  headset's HDMI / DisplayPort audio on the graphics card and switches the card's profile for
  the session if needed.

## Dictation

Speech to text, on this computer. The speech model is downloaded the first time, after asking.
Voice chat's microphone is muted while you dictate.

- **Hold the right stick click**, speak, release:
  - wall up with a text field focused: the text is typed into it (never sent by itself);
  - wall hidden: a short preview on the wrist, then it is said in nearby chat. Press the right
    stick during the preview to cancel.
- **Dictate** on the wrist: press to listen, press again to stop; said in nearby chat.
- `SlipstreamVRDictationLanguage`: `en` (default), another language code, or `auto`.

There is no controller binding for voice chat's push-to-talk.

## Known limits in 1.6

- **Flatpak:** no VR. The Flatpak cannot reach your OpenXR runtime; Start in VR says so. Use the
  tarball, the .deb or the Arch package for VR.
- **Snapshots** are refused while rendering in stereo (log only, no message).
- **RLV vision spheres** are not applied in stereo.
- **Off in stereo:** motion blur, lens flare / dirt, FXAA / SMAA, film grain / sharpening (CAS),
  cel shading and other FX, DLSS Ray Reconstruction (Super Resolution is used), frame generation,
  the selection outline / wireframe, and planar mirror capture (mirrors are ray traced per eye
  instead).
- Media audio does not move to the headset.
- A lost VR session cannot be resumed without restarting.

## Troubleshooting

Log tag `VR` (body tracking: `VRBody`). `VR off for this session: ...` gives the reason a
session did not start; `OpenXR loader: ...` names the loader that was used.
