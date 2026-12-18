## Neu in 0.10.1

**Behoben: Controller zusammen mit der Frame Generation von OFXR.** Mit Eye-Tracking (z. B. Steam Frame) meldet der
Foveated-Layer von OFXR nach 30 Frames eigene Blick-Aktionen an. Eine OpenXR-Session nimmt Aktionen aber nur einmal
an, deshalb scheiterte die eigene Anmeldung des Layers nach etwa 5 Sekunden: Overlay sichtbar, Controller tot. In
Elite meldet der Layer seine Controller-Aktionen jetzt schon nach wenigen Frames an, und OFXR hängt seine
Blick-Aktionen daran an. Danke an nabel0 fürs Melden und Testen!

**Wichtig, Reihenfolge der API-Layer:** ED Overlay Board muss **über** OFXR liegen. Liegt ein Frame-Generation-Layer
darüber, stellt er die Session auf D3D12 um, und das Overlay kann nicht angezeigt werden. Das gilt derzeit auch für
VectorXR. Der Layer schreibt das jetzt klar in sein Log.

Der Layer ist neu: **Elite nach dem Update einmal neu starten.**

**Installation:** `EDOverlayBoard-Setup-<Version>.exe` herunterladen und ausführen. Meldet Windows
„Der Computer wurde durch Windows geschützt“: **Weitere Informationen** → **Trotzdem ausführen**.
Der Installer ist nicht kostenpflichtig signiert; er wird von GitHub Actions aus dem öffentlichen
Quellcode gebaut.

---

## New in 0.10.1

**Fixed: controllers together with OFXR frame generation.** With eye tracking (e.g. Steam Frame), OFXR's foveated
layer attaches its own eye gaze actions after 30 frames. An OpenXR session accepts actions only once, so the layer's
own attach after about 5 seconds failed: overlay visible, controllers dead. In Elite the layer now attaches its
controller actions after a few frames, and OFXR adds its eye gaze actions to that. Thanks to nabel0 for reporting
and testing!

**Important, API layer order:** ED Overlay Board must be **above** OFXR. If a frame generation layer sits above it,
it switches the session to D3D12 and the overlay can't be shown. This currently also applies to VectorXR. The layer
now says so clearly in its log.

The layer is new: **restart Elite once after the update.**

**Installation:** download and run `EDOverlayBoard-Setup-<version>.exe`. If Windows says
"Windows protected your PC": **More info** → **Run anyway**. The installer has no paid code signing
certificate; GitHub Actions builds it from the public source code.
