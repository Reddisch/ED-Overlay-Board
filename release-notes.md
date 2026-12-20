## Neu in 0.13.0

**Das Overlay funktioniert jetzt auch mit Direct3D 12.** Programme zur Frame Generation wie VectorXR stellen Elite auf
Direct3D 12 um. Bisher schaltete sich das Overlay dann ab. Jetzt sind Fenster, Zeiger und VR-Menü auch dort da, und an
der Reihenfolge der OpenXR-Layer muss man für VectorXR nichts ändern.

**Auch das Zuschauerfenster für OBS** läuft in Direct3D-12-Sessions.

Getestet mit VectorXR 0.21.0 auf einer Quest 3 mit Virtual Desktop (VDXR) und einer NVIDIA-Grafikkarte. Wer andere
Headsets, Grafikkarten oder Programme nutzt: Rückmeldungen sind willkommen. Mit Direct3D 11 bleibt alles wie bisher.

Danke an nabel0 für den Hinweis, die Logs und die Tests!

**Installation:** `EDOverlayBoard-Setup-<Version>.exe` herunterladen und ausführen. Meldet Windows
„Der Computer wurde durch Windows geschützt“: **Weitere Informationen** → **Trotzdem ausführen**.
Der Installer ist nicht kostenpflichtig signiert; er wird von GitHub Actions aus dem öffentlichen
Quellcode gebaut.

---

## New in 0.13.0

**The overlay now works with Direct3D 12 as well.** Frame generation tools such as VectorXR switch Elite to Direct3D 12.
Until now the overlay turned itself off in that case. Windows, pointer and VR menu are now available there too, and you
don't have to change the order of the OpenXR layers for VectorXR.

**The spectator window for OBS** also works in Direct3D 12 sessions.

Tested with VectorXR 0.21.0 on a Quest 3 with Virtual Desktop (VDXR) and an NVIDIA graphics card. If you use another
headset, graphics card or tool, feedback is welcome. Nothing changes with Direct3D 11.

Thanks to nabel0 for the report, the logs and the testing!

**Installation:** download and run `EDOverlayBoard-Setup-<version>.exe`. If Windows says
"Windows protected your PC": **More info** → **Run anyway**. The installer has no paid code signing
certificate; GitHub Actions builds it from the public source code.
