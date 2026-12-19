## Neu in 0.12.0

**Tastatur-Hotkeys blockieren keine anderen Programme mehr.** Wer z. B. Pos1 oder Ende belegt hatte, konnte diese
Tasten nirgendwo sonst benutzen, solange ED Overlay Board lief. Jetzt sind die Hotkeys nur aktiv, wenn das Spiel den
Fokus hat. Wer sie wie bisher überall nutzen möchte, schaltet im Reiter *Tasten* die Option „Tastatur-Hotkeys nur,
wenn das Spiel den Fokus hat“ aus. Joystick-Tasten wirken weiterhin immer.

**Fenster über den Titel ausschließen.** Das neue Feld „Fenstertitel enthält nicht“ hilft, wenn ein Programm mehrere
Fenster mit ähnlichen Titeln hat: Für „Elite Navigation“ ohne „Elite Navigation - Compass“ dort `Compass` eintragen.
Mehrere Begriffe werden mit `;` getrennt.

Danke an kickformoney für beide Hinweise!

**Installation:** `EDOverlayBoard-Setup-<Version>.exe` herunterladen und ausführen. Meldet Windows
„Der Computer wurde durch Windows geschützt“: **Weitere Informationen** → **Trotzdem ausführen**.
Der Installer ist nicht kostenpflichtig signiert; er wird von GitHub Actions aus dem öffentlichen
Quellcode gebaut.

---

## New in 0.12.0

**Keyboard hotkeys no longer block other programs.** If you had bound Home or End, for example, you couldn't use these
keys anywhere else while ED Overlay Board was running. Now the hotkeys are only active while the game has the focus. To
use them everywhere as before, switch off "Keyboard hotkeys only while the game has the focus" in the *Bindings* tab.
Joystick buttons still always work.

**Exclude windows by title.** The new field "Window title does not contain" helps when a program has several windows
with similar titles: to get "Elite Navigation" but not "Elite Navigation - Compass", enter `Compass` there. Separate
several texts with `;`.

Thanks to kickformoney for reporting both!

**Installation:** download and run `EDOverlayBoard-Setup-<version>.exe`. If Windows says
"Windows protected your PC": **More info** → **Run anyway**. The installer has no paid code signing
certificate; GitHub Actions builds it from the public source code.
