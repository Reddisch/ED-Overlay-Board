# Changelog

## 0.15.0-beta.1

- Kneeboard: turning pages with hand or controller can be switched off (settings, or *clickable* in the VR menu), so that
  no page is turned by accident. Keys, joystick and the VR menu still turn pages
- 3D models are always visible, also with *Only show when looking at it*, which now only applies to windows. It can still
  be switched on for a single model in its settings
- Fixed: windows stayed invisible in VR (3D models were visible) when Windows ran the app and the game on different
  graphics cards, e.g. integrated graphics and graphics card. The app now switches to the card of the game
- Fixed: all windows disappeared for a few seconds when the app was blocked, e.g. by an SSD that did not respond
- Searching for joysticks no longer interrupts the app every 5 seconds (stutter in the VR menu)
- Log: long interruptions of the app and changes of *Only show when looking at it* are recorded

## 0.14.1

- New 3D radio: satcom receiver (`Satellitenradio.glb`) with amber screen, big knob and folding dish
- New 3D radio: ship radio (`Bordfunk.glb`) with display, honeycomb loudspeaker and a hologram on top

## 0.14.0

- **3D models:** a new window type shows `.glb` models in the cockpit, with real depth and from all sides. Grab them with
  grip, trigger or pinch, turn and move them freely. Three radios are included (valve radio, portable radio, kitchen
  radio), tested in VR; your own models go into the folder `models` next to `config.json`
- App and layer have to be updated together (new version of the shared memory between them)
- Positions for other programs: where the head and the windows are, in the read-only shared memory
  `Local\EDOverlayBoard.Poses.v1` (`src/common/PoseIpc.h`). ED Webradio uses it to let the radio sound from a
  loudspeaker or one of the 3D radios that is moved around in the cockpit with the controllers
- Joystick bindings: hat switches (POV / coolie hat, e.g. on the Thrustmaster T.16000M and TWCS Throttle) can be bound
  like buttons, one action per direction (up, right, down, left). Before, they were not detected at all

## 0.13.0

- The overlay also works in Direct3D 12 sessions, e.g. when a frame generation layer above ED Overlay Board converts
  Elite's session. Before, the overlay was switched off there. Tested in VR with VectorXR 0.21.0 frame
  generation (Quest 3, Virtual Desktop)
- The spectator window works in Direct3D 12 sessions too, also tested in VR with VectorXR

## 0.12.0

- Keyboard hotkeys are only active while the game has the focus. Before, a key such as Home or End bound in ED Overlay
  Board could not be used in any other program. *Bindings* → *Keyboard hotkeys only while the game has the focus*
  (`hotkeysOnlyInGame`) switches back to system-wide hotkeys
- Mirrored program windows: *Window title does not contain* (`titleExcludes`) skips windows by title, e.g. to tell
  "Elite Navigation" from "Elite Navigation - Compass". Several texts are separated by `;`

## 0.11.0

- Mirrored program windows: menus, bookmark folders, drop-down lists and dialogs are visible and clickable in VR.
  On Windows they are windows of their own, so they were missing in the capture and clicks on them hit the program
  window behind. A menu that reaches beyond the program window is moved inside as far as it fits. Tested with
  Chrome (bookmark folder, subfolder) and WinForms (menu, combo box, modal dialog)

## 0.10.1

- Fix: controllers did not work together with OFXR frame generation.
  OFXR's foveated layer attaches its own eye gaze actions after 30 frames when eye tracking is used (e.g. Steam
  Frame); an OpenXR session can have actions attached only once, so the layer's own attach after ~5 s failed
  (`-47`, `XR_ERROR_ACTIONSETS_ALREADY_ATTACHED`). In Elite the layer now attaches its controller actions after a
  few frames, and OFXR adds its eye gaze set to that. Other games keep the ~5 s grace period
- Fix: when a layer above ED Overlay Board attaches actions without any controller bindings (e.g. eye gaze only),
  the layer now suggests its own controller bindings first instead of attaching actions that have none
- Layer log: clearer messages when the session is not D3D11 (a frame generation layer above ED Overlay Board
  converts it to D3D12 - keep ED Overlay Board above OFXR in the layer order) and when another layer attached first

## 0.10.0

- Fix: controllers (pointer dot, clicks, grabbing) did not work in games without any OpenXR controller input of
  their own, such as Elite via EDVR (mouse, keyboard and HOTAS only). The layer only added its actions when someone
  else attached actions - which another overlay (OpenKneeboard) had done so far. Now, when the game shows no
  controller input about 5 s after the session starts, the layer suggests its bindings, attaches its own actions
  and syncs them every frame. Layer log: game input calls and the API layer chain (diagnostics)
- Starter: *Compact view (VR)* - small window with one big button per VR mode (click starts with that mode) and
  the progress, height follows the content, centered on the main monitor; easy to use in the desktop view of
  Virtual Desktop, SteamVR or Meta Horizon Link. *Always on top* keeps the starter in front until a start is clicked
  (`starter.json`: `compact`, `alwaysOnTop`)
- Starter: programs are launched on a worker thread, so the window shows "starting ..." right away instead of
  freezing for seconds (e.g. Elite via Steam in the mode without runtime switch); long error texts wrap
- Starter: when everything runs, the focus goes to the game window (first process name of the program that
  waits for VR), so Elite gets keyboard and VR controller input
- Starter: optional speech output (Windows voices, German or English): the start, a runtime switch with a hint to
  confirm the admin prompt, each program that runs or failed, and the result (`starter.json`: `speech`)

## 0.9.0

- New program **ED Overlay Board Starter** (`EDOverlayBoardStarter.exe`, own Start menu entry and optional
  desktop shortcut in the installer): starts Elite, the VR mode and any number of helper programs in one click.
  VR modes (Desktop, Virtual Desktop/VDXR, SteamVR, Meta Horizon Link, other OpenXR runtimes) switch the active
  OpenXR runtime when needed (one UAC prompt, done on a worker thread) and start the VR program; programs have
  path, arguments, working folder, delay, timeout, "wait for VR" and running detection by process name(s) or window
  title. Detects Steam, Elite, runtimes, VoiceAttack and EDCoPilot on the first start (`starter.json`). Desktop
  shortcut per VR mode, command line `--start --mode <name>`. Optional: the app works without it as before
- Screenshots in the README; settings window opens on a tab given by `EDOB_GUI_TAB=0..3` (for screenshots)

## 0.8.0

- Transparent windows that also work with VDXR: the opacity is now baked into the alpha of the
  texture (same shader as the filter color) instead of relying on
  `XR_KHR_composition_layer_color_scale_bias`. New per-window switch `transparent`, action
  `toggleTransparency` (one window or all) and a button in the VR menu
- No pointer dot on program windows that are not clickable (only moved with the controller /
  joystick); kneeboard pages keep it (where you click turns the page). IPC v11: update app and
  restart Elite
- Kneeboard pages in a panel frame like the VR menu: dark panel with chamfered corners, orange outline
  and a header bar with the window name and the page number. Per-window switch `frame` (settings, VR
  menu "Window look"), action `toggleFrame`

## 0.7.0

- Spectator window for streaming / recording (OBS): the overlay windows reach the headset as separate
  quad layers that only the VR runtime composes, so Elite's mirror window (and OBS) never showed them.
  The layer now renders the left eye of the game with all overlay windows on top into a shared texture,
  the app shows it in the window "ED Overlay Board - Mirror" (add it in OBS as Window Capture).
  Settings `mirror` (off by default), `mirrorWidth` / `mirrorHeight` (1920 x 1080), `mirrorZoom`;
  *General* tab. The game's D3D11 state is saved / restored around the extra pass. IPC v10: update app
  and restart Elite

## 0.6.1

- Aim with the head: the VR menu now checks horizontal and vertical separately whether you are still
  looking at it (width / height of the menu). Before, the smaller side (the width) was used for both, so
  looking down at the bottom row ("Close menu") made the menu run away. Only the layer changes (no IPC
  change): restart Elite after updating

## 0.6.0

- Layout per ship type: window positions, size and visibility are remembered per ship type
  (and separately for SRV, fighter, on foot and taxi). The ship comes from the Elite journal
  (`LoadGame` / `Loadout` / `ShipyardSwap` / `ShipyardNew`), the vehicle from `Status.json`.
  A ship seen for the first time starts with the layout of the last ship. Setting
  `perShipLayouts` (on by default), layouts in `shipLayouts`; *General* tab shows the detected
  ship and lets you delete saved layouts. Only the app changes
- Sounds when windows appear / disappear, matching the show effect (hologram shimmer, zoom whoosh,
  CRT power-on / power-off, a short blip without effect). Settings `showSoundVolume` (0 = off) and
  `showSoundOnLook` (also when looking at / away, off by default); preview when choosing an effect.
  Sounds are now mixed (waveOut), so a click no longer cuts off another sound. Only the app changes
- Pointer smoothing for controllers and hand tracking (setting `pointerSmoothing`, 0-1, default 0.5,
  slider in *General*): adaptive "One Euro" filter (calm while aiming, little lag when moving fast) and
  click steadying: a trigger press / pinch uses the ray from just before it and holds it until the hand
  moves a few degrees, so clicks land where you aimed. Also helps with Virtual Desktop, which turns
  hand tracking into simulated controllers. IPC v8: restart the app and Elite
- Aim with the head (setting `headAim`, checkbox in *General* and in the VR menu): the pointer follows
  the center of the view, trigger / pinch clicks; grabbing and moving windows still uses the hand.
  The dot shows while a hand / controller is tracked. The VR menu then holds still while you look
  around on it and only catches up after looking clearly beside it. IPC v9: restart the app and Elite
- Windows only in the game (setting `onlyInGame`, on by default, checkbox in *General* and in the VR
  menu): in the main menu and while loading only the VR menu is shown. From the journal: `LoadGame` =
  in the game; a new journal, main menu music or `Shutdown` = not. The windows appear with their show
  effect and sound. Only the app changes
- App and layer must both be 0.6.0 (IPC v9): restart the app and Elite after updating

## 0.5.0

- VR menu follows the head: always in the middle of the view at about 55 cm, upright, slightly
  smoothed (1° dead zone, so the text stays calm). It can no longer be grabbed, moved or resized in VR
  (no grab border, header bar is only a title); its size comes from `menuWidth`. Layer + app change
- Gaze information for other programs: the layer publishes per window whether the view direction
  hits it, in the read-only shared memory `Local\EDOverlayBoard.Gaze.v1` (`src/common/GazeIpc.h`).
  Independent of the app/layer protocol (IPC version stays 7, only the layer changes)

## 0.4.0

- Swipe to scroll in program windows (trigger or pinch, like a touch screen, with fling);
  hold still for about 0.5 s first for a normal mouse drag. Per window `dragScroll`, speed `swipeSpeed`
- Horizontal scrolling with the thumbstick
- PC keyboard into a VR window (`toggleKeyboard`, VR menu button): keys go to the program window
  clicked last (blue border), Elite keeps the focus; hotkeys and injected keys still work
- Joystick bindings can be button combinations on one device (`"buttons": [5, 12]`, learned by
  holding the buttons together); a button that is also part of a combination fires alone on release
- Scrolling in SDL/Kivy programs (EDCoPilot) and Tk programs
- IPC version 7 (app and layer must match)

## 0.3.0

- Installer (Inno Setup, per user, no admin rights): registers the OpenXR layer, optional desktop
  shortcut and autostart; uninstalling removes the layer registration
- App runs without a console window, has its own icon and version info
- Data folder falls back to `%LOCALAPPDATA%\EDOverlayBoard` when the program folder is read-only
- Per-window filter color and brightness (dims bright pictures, works with every runtime incl. VDXR)
- Per-window show/hide effects: hologram, zoom, CRT TV
- Click sound for clicks in VR (volume adjustable, 0 = off)
- VR menu: window look section (filter color, brightness, effect); height follows its content
- Mouse input for program windows (click, drag, wheel), German/English UI
- Example config: first window renamed to "Klemmbrett"
- Note: this program was created with the help of AI (Claude by Anthropic)

## 0.2.0

- First version: OpenXR API layer + companion app, window capture, image pages, grabbing with
  controllers and hand tracking, hotkeys and joystick buttons, VR menu
