## Beta 0.15.0-beta.1

**Das ist eine Testversion.** Wer kein Problem mit 0.14.1 hat, kann bei
[0.14.1](https://github.com/Reddisch/ED-Overlay-Board/releases/tag/v0.14.1) bleiben.

**Behoben: Fenster in VR unsichtbar, 3D-Modelle aber sichtbar.** Das passiert, wenn Windows das Programm und das Spiel auf
verschiedenen Grafikkarten laufen lässt, z. B. Prozessorgrafik und Grafikkarte. Im Layer-Log steht dann
`cannot open shared texture (0x80070057)`. ED Overlay Board wechselt jetzt selbst auf die Grafikkarte des Spiels. Mit einem
simulierten Spiel auf einem PC mit zwei Grafikkarten getestet, im echten Spiel noch nicht: Rückmeldungen sind willkommen!

**Außerdem:**

- Klemmbrett: Blättern mit Hand oder Controller lässt sich abschalten (in den Einstellungen oder über *klickbar* im
  VR-Menü), damit nicht versehentlich geblättert wird
- 3D-Modelle sind immer sichtbar, *Nur beim Hinsehen anzeigen* gilt nur noch für Fenster. Pro Modell umstellbar
- Behoben: Fenster verschwanden für einige Sekunden, wenn das Programm blockiert war, z. B. durch eine nicht antwortende SSD
- Die Suche nach Joysticks unterbricht das Programm nicht mehr alle 5 Sekunden (Ruckeln im VR-Menü)

**Wenn Fenster weiterhin fehlen:** bitte `EDOverlayBoard.log` (neben der `EDOverlayBoard.exe`) und
`%LOCALAPPDATA%\EDOverlayBoard\layer-EliteDangerous64.log` schicken.

**Update:** Elite und ED Overlay Board vorher beenden. Die Einstellungen bleiben erhalten.

**Installation:** `EDOverlayBoard-Setup-<Version>.exe` herunterladen und ausführen. Meldet Windows
„Der Computer wurde durch Windows geschützt“: **Weitere Informationen** → **Trotzdem ausführen**.
Der Installer ist nicht kostenpflichtig signiert; er wird von GitHub Actions aus dem öffentlichen
Quellcode gebaut.

---

## Beta 0.15.0-beta.1 (English)

**This is a test version.** If 0.14.1 works for you, you can stay with
[0.14.1](https://github.com/Reddisch/ED-Overlay-Board/releases/tag/v0.14.1).

**Fixed: windows invisible in VR while 3D models are visible.** This happens when Windows runs the program and the game on
different graphics cards, e.g. integrated graphics and graphics card. The layer log then says
`cannot open shared texture (0x80070057)`. ED Overlay Board now switches to the graphics card of the game by itself. Tested
with a simulated game on a PC with two graphics cards, not in the real game yet: feedback is welcome!

**Also new:**

- Kneeboard: turning pages with hand or controller can be switched off (in the settings, or *clickable* in the VR menu), so
  that no page is turned by accident
- 3D models are always visible, *Only show when looking at it* now only applies to windows. Can be changed for each model
- Fixed: windows disappeared for a few seconds when the program was blocked, e.g. by an SSD that did not respond
- Searching for joysticks no longer interrupts the program every 5 seconds (stutter in the VR menu)

**If windows are still missing:** please send `EDOverlayBoard.log` (next to `EDOverlayBoard.exe`) and
`%LOCALAPPDATA%\EDOverlayBoard\layer-EliteDangerous64.log`.

**Update:** close Elite and ED Overlay Board first. Your settings are kept.

**Installation:** download and run `EDOverlayBoard-Setup-<version>.exe`. If Windows says
"Windows protected your PC": **More info** → **Run anyway**. The installer has no paid code signing
certificate; GitHub Actions builds it from the public source code.
