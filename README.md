# ED Overlay Board

[Deutsch](README.de.md) | **English**

Freely movable VR overlay windows for **Elite Dangerous** (and other OpenXR games):
kneeboard pages, EDCoPilot, EDDiscovery, EDMC, a browser with Inara/Spansh – right in the cockpit.

An OpenXR API layer plus a companion app: several desktop windows and images ("kneeboard" pages) float
as panels in VR. You can grab, move, resize and use them (click, scroll, type) with controllers or hand
tracking; recenter with a keyboard hotkey or a HOTAS/joystick button. Works with any OpenXR runtime
(Virtual Desktop VDXR, SteamVR, Meta/Oculus, WMR, Pimax …).

> **Note:** This program was created with the help of AI (Claude by Anthropic) – code, texts and
> installer. It was tested by the author with Quest 3, Virtual Desktop (VDXR) and Elite Dangerous.

![Settings window, tab Windows](docs/images/settings-windows-en.png)

## Features

- **Several windows at once**, each configured separately
- **Sources**
  - `window` – mirrors any desktop window (Windows.Graphics.Capture), optionally cropped
  - `images` – pictures from a folder as kneeboard pages you can turn (PNG, JPG, BMP, GIF, TIFF, WebP)
- **Grab & move** with controllers or **real hand tracking** (`XR_EXT_hand_tracking`)
- **Resize** with the thumbstick or with both hands (pull apart)
- **Use program windows in VR:** click, drag, scroll with the thumbstick or **swipe like on a phone**
  (with fling) – with controllers and hand tracking
- **PC keyboard into a VR window:** type into a program window while Elite keeps the focus
- **Recenter** with a keyboard hotkey **or a joystick/HOTAS button** (DirectInput, up to 128 buttons
  and hat switches, also **button combinations** such as 5 + 12)
- Show/hide single windows or all of them, turn pages, lock interaction
- **Gaze dependent:** windows only appear (and can only be used) when you look towards them
- **Gaze information for other programs:** which window you are looking at, in the read-only shared memory
  `Local\EDOverlayBoard.Gaze.v1` (`src/common/GazeIpc.h`) – e.g. for the joystick control of
  [ED Road to Riches](https://github.com/Reddisch/ED-Road-to-Riches) and [ED Webradio](https://github.com/Reddisch/ED-Webradio)
- **3D models:** window type *3D model* shows `.glb` files in the cockpit, with real depth and from all sides; grab, turn
  and move them freely. Three old radios and two sci-fi ones are included, your own models go into the folder `models` next to `config.json`
  (see [3D models](#3d-models))
- **Positions for other programs:** where the head and the windows are, in the read-only shared memory
  `Local\EDOverlayBoard.Poses.v1` (`src/common/PoseIpc.h`) – ED Webradio lets the radio sound from one of the
  3D radios you place in the cockpit
- **Settings window** (tray icon): add/edit windows, pick a program from a list, "learn" keyboard and
  joystick buttons by pressing them – everything applies immediately
- **VR menu** (e.g. Ctrl+Alt+M): windows on/off, recenter, lock, keyboard, sharpness, brightness,
  effects – usable with controllers or pinch
- **Dimming with a filter color** per window (e.g. against bright PNGs) – works with every runtime, including VDXR
- **Show effects** per window: hologram, zoom, CRT TV
- **Click sound** for clicks in VR and **show / hide sounds** matching the effect (adjustable volume)
- **German / English**
- **Hide the title bar** and trim the edges of mirrored windows
- **Calm picture:** content is pre-filtered with mipmaps to match the display resolution (no shimmer with
  large sources such as 4K kneeboards). `settings.sharpness`: 1.0 = calm, 1.5–2 = sharper
- **Layout per ship type:** window positions and visibility are remembered per ship (and for SRV, fighter,
  on foot, taxi) – the ship is read from the game journal
- **Spectator window for OBS:** the game picture (left eye) with all overlay windows on top, as a desktop
  window for streaming / recording – Elite's own mirror window cannot show them (see below)
- Layout is saved automatically, pointer cursor, frame when pointing at a window, haptics

## Starter (Elite + VR mode + helper programs)

`EDOverlayBoardStarter.exe` (Start menu: *ED Overlay Board Starter*) starts everything for a session in one click.

> **Optional:** you do not need the starter. ED Overlay Board works on its own – start Elite, your VR software and
> the app the way you always did (or let the app start with Windows). The starter only saves clicks, e.g. when you
> switch between several VR runtimes (Virtual Desktop, SteamVR, Meta Horizon Link) or start several helper programs.

<p>
  <img src="docs/images/starter-start-en.png" alt="Starter: Start tab" width="49%">
  <img src="docs/images/starter-vrmodes-en.png" alt="Starter: VR modes tab" width="49%">
</p>


- **VR mode:** Desktop, Virtual Desktop (VDXR), SteamVR, Meta Horizon Link or any other OpenXR runtime. The
  starter switches the active OpenXR runtime when needed (Windows asks once for admin rights, only when another
  runtime is active) and starts the matching VR program (VD Streamer, SteamVR, Meta Horizon Link app).
- **Programs:** any number of entries with path, arguments, working folder, delay, timeout and on/off switch:
  Elite, ED Overlay Board, VoiceAttack, EDCoPilot, ... Entries with *Start only once the VR mode is ready* (Elite by
  default) wait until the runtime was switched and the VR program runs. Programs that are already running are not
  started twice; for programs started through a launcher (Elite via `steam.exe`) the process names to look for can
  be set (`EliteDangerous64, EDLaunch`), or a part of a window title.
- On the first start it detects Steam, Elite, the installed OpenXR runtimes, VoiceAttack and EDCoPilot. Everything
  can be changed in the tabs *Programs* and *VR modes*; settings are kept in `starter.json`.
- *Desktop shortcut for this mode* (tab *VR modes*) creates a shortcut like `Elite - SteamVR` that starts
  everything right away. Command line: `EDOverlayBoardStarter.exe --start --mode "SteamVR"`.
- Whether the headset is really connected (Link, VD) cannot be seen; connect it before Elite starts.
- **In VR before Elite runs:** the overlay only exists inside Elite, but Virtual Desktop, SteamVR (dashboard ->
  Desktop) and Meta Horizon Link (Desktop) show the Windows desktop in the headset. *Compact view (VR)* turns the
  starter into a small window with one big button per VR mode (click = start with that mode), centered on the main
  monitor; *Always on top* keeps it in front of other windows until you start. When
  everything runs, the starter hands the focus to Elite. *Speech* lets a Windows voice say what happens (runtime
  switch and admin prompt, each program that runs or failed, the result).

## Companion tools

Programs made for being mirrored into the cockpit with ED Overlay Board (each with a window for VR and joystick
control while you look at it):

- **[ED Webradio](https://github.com/Reddisch/ED-Webradio)** – internet radio and remote for YouTube Music /
  Spotify in the cockpit style, lowers the music while EDCoPilot or the game speaks. Window entry:
  `"type": "window", "processName": "EDWebradio.exe", "titleContains": "Webradio VR"`
- **[ED Road to Riches](https://github.com/Reddisch/ED-Road-to-Riches)** – Road to Riches routes from Spansh with
  the next target copied to the clipboard. Window entry: `"titleContains": "Road to Riches VR"`

## How it works

```
 EDOverlayBoard.exe  ──(shared memory + shared GPU textures)──►  EDOverlayBoard_Layer.dll
 companion app: window capture,                                  OpenXR API layer in the game:
 kneeboard, config, hotkeys, joystick                            quad layers, grabbing, hand tracking
```

The OpenXR loader loads the DLL into every OpenXR game automatically (like OpenKneeboard).
It only shows something while the companion app is running. App and layer must be the same version.

## Requirements

| | |
|---|---|
| Windows 10 (2004+) / 11 | |
| an **OpenXR runtime** | Virtual Desktop (**VDXR**), SteamVR, Meta/Oculus, WMR, Pimax, Varjo … |
| Elite Dangerous via **OpenXR** | Elite only speaks OpenVR – e.g. **OpenComposite** translates OpenVR → OpenXR (or another way to OpenXR) |
| the game uses **Direct3D 11** or **Direct3D 12** | Elite Dangerous: Direct3D 11; frame generation tools may convert it to Direct3D 12 |

### Setting up Elite Dangerous with OpenComposite

1. Install [OpenComposite](https://gitlab.com/znixian/OpenOVR) – either system-wide with the
   OpenComposite launcher ("Switch to OpenComposite") or for Elite only, by replacing the
   `openvr_api.dll` in the game folder with the one from OpenComposite.
2. For **Virtual Desktop**: choose **VDXR** as the OpenXR runtime in VD. SteamVR is then no longer needed.
3. Start Elite in VR mode as usual.

## Installation & start

**With the installer (recommended):**

1. Download `EDOverlayBoard-Setup-<version>.exe` from the Releases page and run it.
   No administrator rights are needed: it installs to `%LOCALAPPDATA%\Programs\ED Overlay Board`
   and registers the OpenXR layer for your user. Optional: desktop shortcut and "Start with Windows".

   > **Windows warns "Windows protected your PC"?** Click **More info** → **Run anyway**.
   > The warning (Microsoft Defender SmartScreen) appears because the installer has no paid code signing
   > certificate and is new to Microsoft – not because something is wrong with it. The source code is
   > public in this repository and the installer is built from it by GitHub Actions.
2. ED Overlay Board then runs in the notification area of the taskbar (tray icon).
3. Start Elite – the windows appear in front of you. The *Status* tab then shows "Connected to …".

After an update, restart the app and Elite.

Uninstall via Windows Settings → Apps. This unregisters the layer; `config.json` and your pictures
stay in the installation folder.

**Without the installer (ZIP):** extract the release ZIP (e.g. to `C:\Tools\EDOverlayBoard`) and start
`EDOverlayBoard.exe`. On the first start it registers the layer and creates `config.json` from
`resources\config.example.json`. To remove the layer again: `EDOverlayBoard.exe --uninstall-layer`.

`config.json`, the log and the picture folders are next to the exe. If that folder is read-only
(e.g. under `C:\Program Files`), the app uses `%LOCALAPPDATA%\EDOverlayBoard` instead.
The exact location is shown in the *Status* tab under "About".

To switch the layer off temporarily: environment variable `DISABLE_XR_APILAYER_EDOB_OVERLAY_BOARD=1`.

## Settings

![Settings window, tab Bindings](docs/images/settings-bindings-en.png)

- **On the PC:** double-click the tray icon (or start the exe again) to open the settings window.
  Tabs *Windows* (add, delete, choose a program, hide title bar, position/size, swiping),
  *Bindings* (choose an action, click "Keyboard"/"Joystick" and press the key or button(s), Esc = cancel),
  *General* (click sound, swipe speed, …) and *Status*. Closing the window does not quit the app –
  use "Quit" in the tray menu.
- **In VR:** Ctrl+Alt+M (or your own binding for "VR menu on/off") shows the menu in the middle of
  your view, about 55 cm away. It cannot be moved: it goes along with your head (slightly smoothed,
  always upright). Its size is `menuWidth`.
  Controllers: trigger = click, thumbstick = scroll. Hand tracking: pinch = click.
  For each window you can switch: visible, movable and (for program windows) clickable.
  Under "Window look" (choose the window with `<` `>`): filter color, brightness and show effect.
  The button "PC keyboard into window" switches keyboard mode on and off.
- **Language:** German or English, with the slider in the *General* tab or in the VR menu
  (default: Windows display language).

## Using it in VR

| Action | Controllers | Hand tracking |
|---|---|---|
| Grab/move a window | hold grip, move the hand | hold a pinch (thumb + index finger) |
| Grab at the border | grip or trigger on the frame | pinch on the frame |
| Use a program window (e.g. EDCoPilot): click | trigger | short pinch |
| Scroll in program windows | thumbstick up/down/sideways, or hold trigger and swipe | hold a pinch and swipe |
| Drag with the mouse (sliders, scroll bars, selecting text) | hold the trigger still for about 0.5 s, then drag | hold the pinch still for about 0.5 s, then drag |
| Turn kneeboard pages | trigger (right/left half = next/previous) | short pinch |
| Resize | thumbstick up/down while grabbing | grab with the second hand too and pull apart |
| Closer/farther | thumbstick left/right while grabbing | – |
| Two-handed scaling | both grips on the same window | pinch with both hands |

Every movable window has a grab margin around it that shows up as an orange frame while you point at it
(bright = this grabs). The margin never clicks. Windows that cannot be moved have no frame.

Usable program windows (`forwardClicks`, "clickable" in the VR menu) behave like the VR menu: trigger or
pinch is the left mouse button, you move them with grip or by the border. The mouse input goes to the
program as window messages: the game keeps the focus and the real mouse does not move. Works with
Chrome, EDCoPilot and most Win32/WPF/WinForms programs; Firefox ignores such clicks, and programs running
as administrator do not accept the input. Menus, bookmark folders, drop-down lists and dialogs of the program
appear in the picture and can be clicked as well.

**Swipe to scroll** (`dragScroll`, on by default): hold the trigger/pinch and drag to scroll the content
like on a phone (also sideways); letting go while moving keeps it scrolling for a moment. Hold still for
about 0.5 s first, then drag, for a normal mouse drag. Speed: `swipeSpeed` (*General* tab). Some programs
(e.g. EDCoPilot) scroll in whole mouse-wheel notches, so swiping there is a bit steppier.

**PC keyboard into a VR window** (action `toggleKeyboard`, e.g. Ctrl+Alt+K, or the VR menu button): the
keys of the real keyboard go to the program window you clicked last in VR (blue frame); Elite keeps the
focus but does not get the keys. Trigger it again = back to Elite. Your own hotkeys keep working; keys
simulated by programs such as VoiceAttack or EDCoPilot still go to the game. Clicking another program
window sends the keyboard there. The mode only runs while the game runs in VR and ends by itself when
the game is closed. Typing text works in most programs; some programs do not recognize Ctrl/Alt
shortcuts this way.

Controllers work as soon as the game registers controller bindings (OpenComposite does). The layer
only adds its actions to controller profiles the game itself uses and does not change the game
controls. Hand tracking is used when the runtime supports `XR_EXT_hand_tracking` (VDXR, Meta, …) and no
controller is active for that hand.

## 3D models

![The three supplied radios, from the front and from the side](docs/images/radios.png)

*The supplied radios: valve radio (`Roehrenradio.glb`), portable radio (`Kofferradio.glb`), kitchen radio
(`Kuechenradio.glb`). The picture was rendered by the layer outside of the game.*

![Satcom receiver with a folding dish](docs/images/satcom.png)

*Satcom receiver (`Satellitenradio.glb`), seen from the front and from the side with the knob.*

![Ship radio with a spectrum hologram](docs/images/bordfunk.png)

*Ship radio with a hologram (`Bordfunk.glb`).*

1. Settings → *Windows* → **New**, type *3D model*, choose a model. It gets its natural size.
2. In VR, grab it with grip, trigger or a pinch, turn it and put it where you like. Thumbstick while grabbing: size and
   distance. A model lights up when you point at it. *Locked* protects it against being moved by accident.

![Settings window with a 3D model](docs/images/settings-model-en.png)

**Sound from the radio:** name the window `Speaker` and [ED Webradio](https://github.com/Reddisch/ED-Webradio)
(1.1.0 beta 2 or newer, *Spatial sound* switched on) plays from exactly there, also when you turn your head.

**Your own models:** the button *Own...* opens the folder `models` next to `config.json`; put `.glb` files there
(glTF 2.0, up to 256 MB). Textures have to be inside of the file. Animations and transparent materials are not supported.

**Good to know:** the knobs and scales of the radios are decoration. Like all windows, models are drawn on top of the
game, so they do not disappear behind parts of the cockpit. Direct3D 12 sessions (e.g. VectorXR) and grabbing by
hand tracking have not been tried with models yet.

## Configuration (`config.json`)

Everything can be set in the settings window; you do not need to edit the file by hand.

```json
{
  "settings": { "language": "en", "showCursor": true, "haptics": true, "clickVolume": 0.5, "scaleSpeed": 1.0,
                "pushPullSpeed": 0.75, "swipeSpeed": 1.0, "lookToShow": true, "lookMarginDeg": 10,
                "sharpness": 1.0 },
  "windows": [
    { "name": "Kneeboard", "type": "images", "folder": "kneeboard",
      "position": [-0.3, -0.35, -0.45], "rotation": [-40, 30, 0], "width": 0.3 },
    { "name": "EDDiscovery", "type": "window", "processName": "EDDiscovery.exe",
      "position": [0.5, 0.05, -0.75], "rotation": [0, -35, 0], "width": 0.6 },
    { "name": "Browser", "type": "window", "titleContains": "Spansh",
      "crop": [0, 120, 1920, 940], "width": 0.7 }
  ],
  "bindings": [
    { "action": "recenter", "key": "Ctrl+Alt+Numpad5" },
    { "action": "recenter", "joystick": "VKB", "button": 12 },
    { "action": "toggleMenu", "joystick": "T.Flight", "buttons": [5, 12] },
    { "action": "toggleKeyboard", "key": "Ctrl+Alt+K" },
    { "action": "toggleWindow", "window": "Kneeboard", "key": "Ctrl+Alt+Numpad1" }
  ]
}
```

### General (`settings`)

| Field | Meaning |
|---|---|
| `language` | `de`, `en` or empty = Windows display language |
| `showCursor` | show the pointer dot on the windows |
| `haptics` | controller vibration |
| `clickVolume` | click sound volume, 0 = off |
| `mirror` | `true`: spectator window "ED Overlay Board - Mirror" with the game picture and the overlay windows (for OBS) |
| `mirrorWidth` / `mirrorHeight` | size of the spectator picture in pixels (default 1920 x 1080) |
| `mirrorZoom` | 1.0 = as wide as the game picture allows, larger = smaller section (less distorted edges) |
| `onlyInGame` | `true` (default): windows only appear once in the game (not in the main menu / while loading); the VR menu always works |
| `hotkeysOnlyInGame` | `true` (default): keyboard hotkeys only while the game has the focus; `false` = system-wide |
| `headAim` | `true`: aim with the head (center of the view), trigger / pinch clicks, the hand still grabs / moves windows |
| `pointerSmoothing` | VR pointer: 0 = raw, 1 = strongest smoothing + holding the ray while clicking (hand tracking: 0.5-0.8) |
| `showSoundVolume` | volume of the show / hide sound (matches the window's effect), 0 = off |
| `showSoundOnLook` | `true`: that sound also plays when a window appears / disappears by looking at it / away |
| `scaleSpeed` / `pushPullSpeed` | speed of resizing / changing the distance with the thumbstick |
| `swipeSpeed` | swipe scrolling speed |
| `lookToShow` / `lookMarginDeg` | only show windows when looking at them / extra angle around a window |
| `sharpness` | 1.0 = calm picture, 1.5–2 = sharper, may shimmer |
| `menuWidth` | width of the VR menu in meters |
| `perShipLayouts` | remember window position, size and visibility per ship type (default `true`); stored in `shipLayouts` |

### Windows (`windows`, max. 15)

| Field | Meaning |
|---|---|
| `name` | display name, referenced by bindings |
| `type` | `window`, `images` or `model` |
| `processName` | (window) process name, e.g. `EDDiscovery.exe`, `EDMarketConnector.exe`, `msedge.exe` |
| `titleContains` | (window) part of the window title (case-insensitive) |
| `titleExcludes` | (window) skip windows with this text in the title (case-insensitive), several separated by `;` |
| `hideTitleBar` | (window) show only the content area – without title bar and border |
| `trim` | (window) additionally cut off edges `[left, top, right, bottom]` in pixels |
| `crop` | (window) region `[x, y, width, height]` in pixels, e.g. to cut off browser bars |
| `captureCursor` | (window) include the mouse cursor |
| `forwardClicks` | (window) usable in VR with trigger/pinch/thumbstick – click, drag, scroll (default `true`) |
| `forwardClicks` | (images) `false` = the kneeboard ignores clicks and pinches, so no page is turned by accident; keys, joystick and VR menu still turn pages (default `true`). With `locked` it cannot be moved either |
| `dragScroll` | (window) hold and swipe scrolls like on a touch screen (default `true`) |
| `folder` / `images` | (images) picture folder or file list, relative to config.json |
| `model` | (model) `.glb` file: a name from the folder `models` next to config.json or a supplied model, e.g. `Roehrenradio.glb` |
| `position` | meters relative to the recentered head position: x = right, y = up, −z = forward |
| `rotation` | degrees: `[pitch, yaw, roll]` |
| `width` | width in meters (the height follows from the aspect ratio) |
| `opacity` | 0.05 – 1.0, the cockpit shows through the window (works with every runtime, including VDXR) |
| `frame` | kneeboard (`images`): `false` = plain picture without the frame with title and page number |
| `transparent` | `false` = opacity switched off (window opaque), toggled by `toggleTransparency` |
| `tint` | filter color `[r, g, b]` (0 – 1), multiplied onto the content; white = unchanged, e.g. `[1.0, 0.62, 0.25]` = amber |
| `brightness` | 0.1 – 1.0, dims the content further (works with every runtime, including VDXR) |
| `effect` | show effect: `none`, `hologram`, `zoom` or `tv` (also runs when hiding and when looking towards/away) |
| `visible` | visible at start |
| `locked` | the window cannot be grabbed (no frame; a pinch clicks immediately) |
| `lookToShow` | `true` = only visible and usable when looking towards it; `false` = always visible (default: `settings.lookToShow`, 3D models: `false`) |

Position, rotation, size, visibility and page are written back automatically when you move things.
The mirrored window may be behind the game but must **not be minimized**.

### Bindings (`bindings`)

| `action` | Effect |
|---|---|
| `recenter` | realign the windows in front of the current view direction |
| `toggleAll` | show/hide all windows |
| `toggleWindow` | show/hide one window (`window`) |
| `nextPage` / `prevPage` | turn a kneeboard page (`window`, empty = all) |
| `toggleInteraction` | lock/unlock grabbing (against moving things by accident) |
| `toggleMenu` | show/hide the VR menu |
| `toggleTransparency` | Opacity of the window (or all windows) on/off |
| `toggleFrame` | Kneeboard frame (title bar with page number) on/off |
| `toggleKeyboard` | PC keyboard to the program window clicked last in VR / back to the game |
| `openSettings` | open the settings window on the PC |

- **Keyboard:** `"key": "Ctrl+Alt+Numpad5"` – modifiers `Ctrl`, `Alt`, `Shift`, `Win`; keys `A`–`Z`, `0`–`9`,
  `F1`–`F24`, `Numpad0`–`Numpad9`, `NumpadAdd`, `Home`, `End`, `PageUp`, `Insert`, `Pause`, …
  Works while the game has the focus; in other programs the keys behave as usual. With
  `"hotkeysOnlyInGame": false` the hotkeys work system-wide, and other programs no longer get these keys.
- **Joystick:** `"joystick": "<part of the device name>", "button": <number>`. To show names and numbers:
  ```
  EDOverlayBoard.exe --joysticks
  ```
  **Hat switches** (POV, coolie hat) count as buttons 129–132 = up, right, down, left (second hat: 133–136, …).
  Buttons are not read exclusively: the same button can also be bound in Elite, e.g. to *"Reset HMD orientation"*.
  **Combinations** on one device: `"buttons": [5, 12]` (in the settings window: hold the buttons together,
  then release). If a button is bound alone and also in a combination, the single binding fires on
  release – and only if the combination was not used meanwhile (e.g. button 5 as a "shift" button).

## Streaming / recording (OBS)

The overlay windows are not part of the game's picture: the layer hands them to the VR runtime as
separate layers, which only puts them on top in the headset. That is why they are missing from Elite's
own mirror window and from an OBS capture of the game.

For streaming, switch on **Settings → General → Spectator window**. The window
"ED Overlay Board - Mirror" shows the left eye with all overlay windows (as in the headset, including the
VR menu and the pointer). In OBS add a **Window Capture** of `[EDOverlayBoard.exe] ED Overlay Board - Mirror`
(capture method "Windows 10"). The window may be covered by other windows, but it must not be minimized.
Resolution and zoom are in the settings; closing the window switches it off.

## Troubleshooting

- App log: `EDOverlayBoard.log` in the data folder (next to the exe, or `%LOCALAPPDATA%\EDOverlayBoard`)
- Layer log (in the game): `%LOCALAPPDATA%\EDOverlayBoard\layer-<game>.log`
- No windows in the game → is there anything in the layer log at all? If not, the game does not run via
  OpenXR (check OpenComposite) or the layer is not registered (start the app once).
- App and layer do not connect → are both the same version? After an update, restart the app and the game.
- `cannot open shared texture … different GPU` → app and game run on different graphics cards
  (laptop with iGPU). The app switches to the game's card by itself, so the line may appear once when the game
  starts. If the windows stay away, assign both the same GPU in the Windows graphics settings.
- Scrolling/clicking does not reach a program → does the app log show "mouse wheel" or "click at"?
  Programs running as administrator do not accept the input.

## Building it yourself

Requirements: Visual Studio 2022 with "Desktop development with C++", Windows SDK 10.0.19041+,
CMake ≥ 3.20 (included in Visual Studio).

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

The OpenXR SDK headers and nlohmann/json are downloaded automatically (pinned versions) during configure.
Output in `build\bin\Release\`: `EDOverlayBoard.exe`, `EDOverlayBoard_Layer.dll`, `EDOverlayBoard_Layer.json`.

Note: while an OpenXR game is running, the layer DLL is locked and cannot be rebuilt.

**Building the installer** (also needs [Inno Setup 6](https://jrsoftware.org/isdl.php)):

```
powershell -ExecutionPolicy Bypass -File installer\build-installer.ps1
```

Output: `dist\EDOverlayBoard-Setup-<version>.exe`. A git tag `v*` makes the GitHub Action create a
release with the ZIP and the installer. Its description is taken from `release-notes.md` – write the notes
for the new version there (German and English) before tagging; the build stops if the file does not
mention the tag's version.

## Project structure

```
src/app/      companion app
  main.cpp                 command line, layer registration at start
  App.*                    main loop, shared textures, actions, saving
  WindowCaptureSource.*    window mirroring (Windows.Graphics.Capture), mouse input, swiping
  ImageSource.*            kneeboard pictures (WIC)
  ModelFile.*              reads .glb files (3D models)
  ModelSource.*            passes a 3D model on to the layer
  HotkeyManager.*          global keyboard hotkeys
  KeyboardCapture.*        PC keyboard into a VR window (low-level keyboard hook)
  JoystickManager.*        DirectInput joystick buttons and combinations
  LayerRegistration.*      registers the OpenXR implicit layer in HKCU
  Config.*, D3D.*          config.json, D3D11, placeholder panels, filter color (shader)
  Gui.*                    settings window and VR menu (Dear ImGui)
  Sounds.*                 click and show / hide sounds
src/starter/  starter (EDOverlayBoardStarter.exe): VR mode / OpenXR runtime switch, program list, window
src/layer/    OpenXR API layer (DLL)
  Layer.cpp                loader negotiation, intercepted OpenXR functions
  OverlaySession.*         swapchains, quad layers, grabbing/scaling/recentering
  ModelRenderer.*          draws 3D models for each eye
  Input.*                  own actions (merged into the game's bindings), hand tracking
src/common/   Ipc.h (shared memory protocol), ModelIpc.h (3D models), GazeIpc.h / PoseIpc.h (for other programs), VrMath.h, Log
resources/    EDOverlayBoard_Layer.json (layer manifest), config.example.json, icon, models (3D radios)
tools/        make_radios.py, make_satcom.py and make_bordfunk.py build the 3D radios (Python with numpy and Pillow)
installer/    Inno Setup script and installer build script
```

## Roadmap

- Vulkan in the layer (for other games)
- Right-click and double-click in mirrored windows
- PDF pages as kneeboard
- Pin windows to the head/hand

## Legal

License: MIT (see [LICENSE](LICENSE)). Uses [Dear ImGui](https://github.com/ocornut/imgui) (MIT),
[nlohmann/json](https://github.com/nlohmann/json) (MIT) and the OpenXR SDK headers (Apache 2.0).
Elite Dangerous is a trademark of Frontier Developments plc. This project is an unofficial fan tool and
is not affiliated with Frontier Developments, Valve, Khronos or Virtual Desktop.
Inspired by OpenKneeboard, but developed independently.

Made with the help of AI: the source code, the texts and the installer were written together with
Claude (Anthropic); idea, requirements, testing and publishing: Reddisch.
