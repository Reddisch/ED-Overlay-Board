# ED Overlay Board

**Deutsch** | [English](README.md)

Frei verschiebbare VR-Overlay-Fenster für **Elite Dangerous** (und andere OpenXR-Spiele):
Kneeboard-Seiten, EDCoPilot, EDDiscovery, EDMC, ein Browser mit Inara/Spansh – direkt im Cockpit.

OpenXR-API-Layer plus Begleit-App: Mehrere Desktop-Fenster und Bilder („Kneeboard“-Seiten) schweben als
Panels im VR. Sie lassen sich mit Controllern oder Handtracking greifen, verschieben, vergrößern und
bedienen (klicken, scrollen, tippen); Zentrieren per Tastatur-Hotkey oder HOTAS-/Joystick-Taste.
Funktioniert mit jeder OpenXR-Runtime (Virtual Desktop VDXR, SteamVR, Meta/Oculus, WMR, Pimax …).

> **Hinweis:** Dieses Programm wurde mit Hilfe von KI (Claude von Anthropic) erstellt –
> Code, Texte und Installer. Getestet wurde es vom Autor mit Quest 3, Virtual Desktop (VDXR) und Elite Dangerous.

![Einstellungsfenster, Reiter Fenster](docs/images/settings-windows-de.png)

## Funktionen

- **Mehrere Fenster gleichzeitig**, jedes einzeln konfigurierbar
- **Quellen**
  - `window` – spiegelt ein beliebiges Desktop-Fenster (Windows.Graphics.Capture), optional zugeschnitten
  - `images` – Bilder aus einem Ordner als blätterbare Kneeboard-Seiten (PNG, JPG, BMP, GIF, TIFF, WebP)
- **Greifen & Verschieben** mit Controllern oder **echtem Handtracking** (`XR_EXT_hand_tracking`)
- **Größe ändern** per Thumbstick oder mit beiden Händen (auseinanderziehen)
- **Programmfenster im VR bedienen:** klicken, ziehen, scrollen per Stick oder **Wischen wie am Handy**
  (mit Schwung) – mit Controller und Handtracking
- **PC-Tastatur ins VR-Fenster:** tippen in ein Programmfenster, während Elite den Fokus behält
- **Zentrieren** per Tastatur-Hotkey **oder Joystick-/HOTAS-Taste** (DirectInput, bis zu 128 Tasten
  und Coolie-Hats, auch **Tastenkombinationen** wie 5 + 12)
- Fenster einzeln/alle ein-/ausblenden, Seiten blättern, Interaktion sperren
- **Blickabhängig:** Fenster erscheinen nur, wenn man in ihre Richtung schaut, und sind nur dann bedienbar
- **Blickinformation für andere Programme:** welches Fenster gerade angesehen wird, im schreibgeschützten
  Shared Memory `Local\EDOverlayBoard.Gaze.v1` (`src/common/GazeIpc.h`) – z. B. für die Joystick-Steuerung von
  [ED Road to Riches](https://github.com/Reddisch/ED-Road-to-Riches) und [ED Webradio](https://github.com/Reddisch/ED-Webradio)
- **3D-Modelle:** Der Fenstertyp *3D-Modell* zeigt `.glb`-Dateien im Cockpit, mit echter Tiefe und von allen Seiten;
  greifen, frei drehen und verschieben. Drei alte Radios und zwei Sci-Fi-Radios sind dabei, eigene Modelle kommen in den Ordner `models` neben
  der `config.json` (siehe [3D-Modelle](#3d-modelle))
- **Positionen für andere Programme:** wo Kopf und Fenster sind, im schreibgeschützten Shared Memory
  `Local\EDOverlayBoard.Poses.v1` (`src/common/PoseIpc.h`) – ED Webradio lässt damit das Radio aus einem der
  3D-Radios klingen, das man im Cockpit platziert
- **Einstellungsfenster** (Tray-Icon): Fenster anlegen/bearbeiten, Programm aus Liste wählen, Tastatur- und
  Joystick-Tasten per Tastendruck „lernen“ – alles wirkt sofort
- **VR-Menü** (z. B. Strg+Alt+M): Fenster ein/aus, Zentrieren, Sperren, Tastatur, Schärfe, Helligkeit,
  Effekte – mit Controller oder Pinch bedienbar
- **Abdunkeln mit Filterfarbe** pro Fenster (z. B. helle PNGs gegen Blenden) – funktioniert mit jeder Runtime, auch VDXR
- **Einblendeffekte** pro Fenster: Hologramm, Zoom, Röhren-TV
- **Klickgeräusch** bei Klicks im VR und **Ein-/Ausblendgeräusche** passend zum Effekt (Lautstärke einstellbar)
- **Deutsch / Englisch**
- **Titelleiste ausblenden** und Ränder abschneiden für gespiegelte Fenster
- **Ruhiges Bild:** Inhalte werden per Mipmapping passend zur Displayauflösung vorgefiltert (kein Flimmern
  bei großen Quellen wie 4K-Kneeboards). `settings.sharpness`: 1.0 = ruhig, 1.5–2 = schärfer
- **Layout pro Schiffstyp:** Fensterpositionen und Sichtbarkeit werden pro Schiff gemerkt (und für SRV,
  Fighter, zu Fuß, Taxi) – das Schiff wird aus dem Journal des Spiels gelesen
- **Zuschauerfenster für OBS:** Spielbild (linkes Auge) mit allen Overlay-Fenstern als Desktop-Fenster zum
  Streamen / Aufnehmen – im Spiegelfenster von Elite sind sie nicht zu sehen (siehe unten)
- Layout wird automatisch gespeichert, Zeiger-Cursor, Rahmen beim Anvisieren, Haptik

## Starter (Elite + VR-Modus + Helfer-Programme)

`EDOverlayBoardStarter.exe` (Startmenü: *ED Overlay Board Starter*) startet alles für eine Runde mit einem Klick.

> **Optional:** Der Starter ist nicht nötig. ED Overlay Board funktioniert auch allein – Elite, die VR-Software und
> die App wie gewohnt starten (oder die App mit Windows starten lassen). Der Starter spart nur Klicks, z. B. wenn man
> zwischen mehreren VR-Runtimes wechselt (Virtual Desktop, SteamVR, Meta Horizon Link) oder mehrere Helfer-Programme startet.

<p>
  <img src="docs/images/starter-start-de.png" alt="Starter: Reiter Start" width="49%">
  <img src="docs/images/starter-vrmodes-de.png" alt="Starter: Reiter VR-Modi" width="49%">
</p>


- **VR-Modus:** Desktop, Virtual Desktop (VDXR), SteamVR, Meta Horizon Link oder jede andere OpenXR-Runtime. Der
  Starter stellt bei Bedarf die aktive OpenXR-Runtime um (Windows fragt einmal nach Admin-Rechten, nur wenn eine
  andere Runtime aktiv ist) und startet das passende VR-Programm (VD Streamer, SteamVR, Meta-Horizon-Link-App).
- **Programme:** beliebig viele Einträge mit Pfad, Argumenten, Arbeitsordner, Verzögerung, Zeitlimit und
  An/Aus-Haken: Elite, ED Overlay Board, VoiceAttack, EDCoPilot, ... Einträge mit *Erst starten, wenn der VR-Modus
  bereit ist* (Elite von Haus aus) warten, bis die Runtime umgestellt ist und das VR-Programm läuft. Was schon
  läuft, wird nicht doppelt gestartet; bei Programmen, die über einen Starter laufen (Elite über `steam.exe`),
  lassen sich die gesuchten Prozessnamen (`EliteDangerous64, EDLaunch`) oder ein Teil des Fenstertitels angeben.
- Beim ersten Start erkennt er Steam, Elite, die installierten OpenXR-Runtimes, VoiceAttack und EDCoPilot. Alles
  lässt sich in den Reitern *Programme* und *VR-Modi* ändern; gespeichert wird in `starter.json`.
- *Desktop-Verknüpfung für diesen Modus* (Reiter *VR-Modi*) legt eine Verknüpfung wie `Elite - SteamVR` an, die
  sofort alles startet. Befehlszeile: `EDOverlayBoardStarter.exe --start --mode "SteamVR"`.
- Ob die Brille wirklich verbunden ist (Link, VD), kann der Starter nicht sehen; vor dem Elite-Start verbinden.
- **In VR, bevor Elite läuft:** Das Overlay gibt es nur in Elite, aber Virtual Desktop, SteamVR (Dashboard ->
  Desktop) und Meta Horizon Link (Desktop) zeigen den Windows-Desktop in der Brille. *Kompaktansicht (VR)* macht den
  Starter zu einem kleinen Fenster mit einem großen Knopf pro VR-Modus (Klick = mit diesem Modus starten), mittig
  auf dem Hauptmonitor; *Immer im Vordergrund* hält es vor anderen Fenstern, bis man startet. Wenn
  alles läuft, gibt der Starter den Fokus an Elite. *Sprachausgabe* lässt eine Windows-Stimme sagen, was passiert
  (Runtime-Umstellung und Admin-Abfrage, jedes Programm, das läuft oder nicht startet, das Ergebnis).

## Passende Programme

Programme, die fürs Spiegeln ins Cockpit mit ED Overlay Board gemacht sind (jeweils mit eigenem VR-Fenster und
Joystick-Steuerung, solange man hinschaut):

- **[ED Webradio](https://github.com/Reddisch/ED-Webradio)** – Internetradio und Fernbedienung für YouTube Music /
  Spotify im Cockpit-Stil, senkt die Musik ab, während EDCoPilot oder das Spiel spricht. Fenster-Eintrag:
  `"type": "window", "processName": "EDWebradio.exe", "titleContains": "Webradio VR"`
- **[ED Road to Riches](https://github.com/Reddisch/ED-Road-to-Riches)** – Road-to-Riches-Routen von Spansh, das
  nächste Ziel landet in der Zwischenablage. Fenster-Eintrag: `"titleContains": "Road to Riches VR"`

## Wie es funktioniert

```
 EDOverlayBoard.exe  ──(Shared Memory + geteilte GPU-Texturen)──►  EDOverlayBoard_Layer.dll
 Begleit-App: Fenster-Capture,                                     OpenXR-API-Layer im Spiel:
 Kneeboard, Config, Hotkeys, Joystick                              Quad-Layer, Greifen, Handtracking
```

Die DLL wird vom OpenXR-Loader automatisch in jedes OpenXR-Spiel geladen (wie bei OpenKneeboard).
Sie zeigt nur dann etwas an, wenn die Begleit-App läuft. App und Layer müssen dieselbe Version haben.

## Voraussetzungen

| | |
|---|---|
| Windows 10 (2004+) / 11 | |
| eine **OpenXR-Runtime** | Virtual Desktop (**VDXR**), SteamVR, Meta/Oculus, WMR, Pimax, Varjo … |
| Elite Dangerous über **OpenXR** | Elite spricht nur OpenVR – z. B. **OpenComposite** übersetzt OpenVR → OpenXR (oder ein anderer Weg zu OpenXR) |
| Spiel nutzt **Direct3D 11** oder **Direct3D 12** | Elite Dangerous: Direct3D 11; Frame-Generation-Programme stellen es teils auf Direct3D 12 um |

### Elite Dangerous mit OpenComposite einrichten

1. [OpenComposite](https://gitlab.com/znixian/OpenOVR) installieren – entweder systemweit über den
   OpenComposite-Launcher („Switch to OpenComposite“) oder nur für Elite, indem die `openvr_api.dll`
   im Spielordner durch die von OpenComposite ersetzt wird.
2. Für **Virtual Desktop**: in VD als OpenXR-Runtime **VDXR** wählen. SteamVR wird dann nicht mehr benötigt.
3. Elite normal im VR-Modus starten.

## Installation & Start

**Mit Installer (empfohlen):**

1. `EDOverlayBoard-Setup-<version>.exe` von der Releases-Seite herunterladen und ausführen.
   Es werden keine Administratorrechte benötigt: installiert wird nach
   `%LOCALAPPDATA%\Programs\ED Overlay Board`, der OpenXR-Layer wird für deinen Benutzer registriert.
   Optional: Desktop-Verknüpfung und „Mit Windows starten“.

   > **Windows meldet „Der Computer wurde durch Windows geschützt“?** Auf **Weitere Informationen** →
   > **Trotzdem ausführen** klicken. Die Warnung (Microsoft Defender SmartScreen) kommt, weil der
   > Installer kein kostenpflichtiges Code-Signing-Zertifikat hat und für Microsoft neu ist – nicht,
   > weil etwas damit nicht stimmt. Der Quellcode ist in diesem Repository öffentlich, der Installer
   > wird daraus von GitHub Actions gebaut.
2. ED Overlay Board läuft danach im Infobereich der Taskleiste (Tray-Icon).
3. Elite starten – die Fenster erscheinen vor dir. Im Reiter *Status* steht dann „Verbunden mit …“.

Nach einem Update App und Elite neu starten.

Deinstallieren über Windows-Einstellungen → Apps. Dabei wird der Layer abgemeldet;
`config.json` und deine Bilder bleiben im Installationsordner erhalten.

**Ohne Installer (ZIP):** Release-ZIP entpacken (z. B. nach `C:\Tools\EDOverlayBoard`) und
`EDOverlayBoard.exe` starten. Beim ersten Start wird der Layer registriert und `config.json` aus
`resources\config.example.json` erzeugt. Layer wieder entfernen: `EDOverlayBoard.exe --uninstall-layer`.

`config.json`, Log und Bilderordner liegen neben der exe. Ist dieser Ordner schreibgeschützt
(z. B. unter `C:\Program Files`), verwendet die App stattdessen `%LOCALAPPDATA%\EDOverlayBoard`.
Der genaue Ort steht im Reiter *Status* unter „Über“.

Den Layer kurzfristig abschalten: Umgebungsvariable `DISABLE_XR_APILAYER_EDOB_OVERLAY_BOARD=1`.

## Einstellungen

![Einstellungsfenster, Reiter Tasten](docs/images/settings-bindings-de.png)

- **Am PC:** Doppelklick auf das Tray-Icon (oder erneuter Start der exe) öffnet das Einstellungsfenster.
  Reiter *Fenster* (anlegen, löschen, Programm auswählen, Titelleiste ausblenden, Position/Größe, Wischen),
  *Tasten* (Aktion wählen, „Tastatur“/„Joystick“ anklicken und die Taste(n) drücken, Esc = abbrechen),
  *Allgemein* (u. a. Klickgeräusch, Wisch-Tempo) und *Status*. Schließen des Fensters beendet die App
  nicht – „Beenden“ im Tray-Menü.
- **Im VR:** Strg+Alt+M (oder eine eigene Belegung „VR-Menü ein/aus“) zeigt das Menü in der Mitte
  deines Blickfelds, etwa 55 cm entfernt. Es ist nicht verschiebbar: Es geht mit der Kopfbewegung mit
  (leicht geglättet, immer aufrecht). Die Größe stellt `menuWidth` ein.
  Controller: Trigger = klicken, Stick = scrollen. Handtracking: Pinch = klicken.
  Pro Fenster lässt sich dort umschalten: sichtbar, verschiebbar und (bei Programmfenstern) klickbar.
  Unter „Fenster-Darstellung“ (Fenster mit `<` `>` wählen): Filterfarbe, Helligkeit und Einblendeffekt.
  Der Knopf „PC-Tastatur ins Fenster“ schaltet den Tastatur-Modus ein und aus.
- **Sprache:** Deutsch oder Englisch, per Schieberegler im Reiter *Allgemein* oder im VR-Menü
  (Standard: Windows-Anzeigesprache).

## Bedienung im VR

| Aktion | Controller | Handtracking |
|---|---|---|
| Fenster greifen/verschieben | Grip halten, Hand bewegen | Pinch (Daumen + Zeigefinger) halten |
| Am Rand greifen | Grip oder Trigger auf dem Rahmen | Pinch auf dem Rahmen |
| Programmfenster bedienen (z. B. EDCoPilot): klicken | Trigger | kurzer Pinch |
| In Programmfenstern scrollen | Stick hoch/runter/seitlich oder Trigger halten und wischen | Pinch halten und wischen |
| Ziehen mit der Maus (Schieberegler, Scrollbalken, Text markieren) | Trigger ca. 0,5 s still halten, dann ziehen | Pinch ca. 0,5 s still halten, dann ziehen |
| Kneeboard blättern | Trigger (rechte/linke Hälfte = vor/zurück) | kurzer Pinch |
| Größe ändern | beim Greifen Stick hoch/runter | mit zweiter Hand ebenfalls greifen und auseinanderziehen |
| Abstand näher/weiter | beim Greifen Stick links/rechts | – |
| Zwei-Hand-Skalierung | beide Grips am selben Fenster | beide Hände pinchen |

Um jedes verschiebbare Fenster liegt ein Greifrand, der beim Zeigen als oranger Rahmen erscheint
(hell = hier wird gegriffen). Auf dem Rand wird nie geklickt. Nicht verschiebbare Fenster haben keinen Rahmen.

Bedienbare Programmfenster (`forwardClicks`, im VR-Menü „klickbar“) verhalten sich wie das VR-Menü:
Trigger bzw. Pinch ist die linke Maustaste, verschoben wird mit Grip oder über den Rand. Die Maus-Eingaben
gehen als Fensternachrichten an das Programm: Das Spiel behält den Fokus, die echte Maus bewegt sich nicht.
Funktioniert mit Chrome, EDCoPilot und den meisten Win32-/WPF-/WinForms-Programmen; Firefox ignoriert solche
Klicks, und Programme, die als Administrator laufen, nehmen die Eingaben nicht an. Menüs, Lesezeichen-Ordner,
Auswahllisten und Dialoge des Programms erscheinen mit im Bild und lassen sich ebenfalls anklicken.

**Wischen scrollt** (`dragScroll`, Standard an): Trigger/Pinch halten und ziehen scrollt den Inhalt wie
am Handy (auch seitlich), Loslassen in der Bewegung scrollt mit Schwung weiter. Wer erst ca. 0,5 s still
hält und dann zieht, zieht wie mit der Maus. Tempo: `swipeSpeed` (Reiter *Allgemein*). In manchen
Programmen (z. B. EDCoPilot) wird in ganzen Mausrad-Rasten gescrollt, dort ist das Wischen etwas stufiger.

**PC-Tastatur ins VR-Fenster** (Aktion `toggleKeyboard`, z. B. Strg+Alt+K, oder Knopf im VR-Menü): Die
Tasten der echten Tastatur gehen an das zuletzt im VR angeklickte Programmfenster (blauer Rahmen), Elite
behält den Fokus, bekommt die Tasten aber nicht. Erneut auslösen = zurück an Elite. Eigene Hotkeys
funktionieren weiter; Tasten, die Programme wie VoiceAttack oder EDCoPilot simulieren, gehen weiter an das
Spiel. Ein Klick in ein anderes Programmfenster lenkt die Tastatur dorthin. Der Modus läuft nur, solange
das Spiel im VR läuft, und endet von selbst, wenn es beendet wird. Text tippen klappt in den meisten
Programmen; Tastenkürzel mit Strg/Alt erkennen manche Programme so nicht.

Controller funktionieren, sobald das Spiel Controller-Bindings anmeldet (OpenComposite tut das).
Der Layer hängt seine Aktionen nur an Controller-Profile an, die das Spiel selbst nutzt, und verändert
die Spielsteuerung nicht. Handtracking wird genutzt, wenn die Runtime `XR_EXT_hand_tracking` kann
(VDXR, Meta, …) und für die jeweilige Hand kein Controller aktiv ist.

## 3D-Modelle

![Die drei mitgelieferten Radios von vorne und von der Seite](docs/images/radios.png)

*Die mitgelieferten Radios: Röhrenradio (`Roehrenradio.glb`), Kofferradio (`Kofferradio.glb`), Küchenradio
(`Kuechenradio.glb`). Das Bild hat der Layer außerhalb des Spiels gezeichnet.*

![Satellitenradio mit Faltantenne](docs/images/satcom.png)

*Satellitenradio (`Satellitenradio.glb`), von vorne und von der Seite mit dem Drehknopf.*

![Bordfunk-Radio mit Spektrum-Hologramm](docs/images/bordfunk.png)

*Bordfunk-Radio mit Hologramm (`Bordfunk.glb`).*

1. Einstellungen → *Fenster* → **Neu**, Typ *3D-Modell*, Modell auswählen. Es bekommt seine natürliche Größe.
2. In VR mit Grip, Trigger oder Pinch greifen, drehen und hinstellen, wo man will. Stick beim Greifen: Größe und
   Abstand. Zeigt man auf ein Modell, leuchtet es auf. *Gesperrt* schützt vor versehentlichem Verschieben.

![Einstellungsfenster mit einem 3D-Modell](docs/images/settings-model-de.png)

**Ton aus dem Radio:** Das Fenster `Lautsprecher` nennen, dann spielt
[ED Webradio](https://github.com/Reddisch/ED-Webradio) (ab 1.1.0 Beta 2, *Raumklang* eingeschaltet) genau von dort,
auch wenn man den Kopf dreht.

**Eigene Modelle:** Die Schaltfläche *Eigene...* öffnet den Ordner `models` neben der `config.json`; dort `.glb`-Dateien
ablegen (glTF 2.0, bis 256 MB). Texturen müssen in der Datei stecken. Animationen und durchsichtige Materialien werden
nicht unterstützt.

**Gut zu wissen:** Knöpfe und Skalen der Radios sind Deko. Wie alle Fenster werden Modelle über das Spiel gezeichnet,
sie verschwinden also nicht hinter Cockpitteilen. Direct3D-12-Sessions (z. B. VectorXR) und das Greifen per
Handtracking sind mit Modellen noch nicht ausprobiert.

## Konfiguration (`config.json`)

Alles lässt sich im Einstellungsfenster einstellen; die Datei muss man nicht von Hand bearbeiten.

```json
{
  "settings": { "language": "de", "showCursor": true, "haptics": true, "clickVolume": 0.5, "scaleSpeed": 1.0,
                "pushPullSpeed": 0.75, "swipeSpeed": 1.0, "lookToShow": true, "lookMarginDeg": 10,
                "sharpness": 1.0 },
  "windows": [
    { "name": "Klemmbrett", "type": "images", "folder": "klemmbrett",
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
    { "action": "toggleWindow", "window": "Klemmbrett", "key": "Ctrl+Alt+Numpad1" }
  ]
}
```

### Allgemein (`settings`)

| Feld | Bedeutung |
|---|---|
| `language` | `de`, `en` oder leer = Windows-Anzeigesprache |
| `showCursor` | Zeiger-Punkt auf den Fenstern anzeigen |
| `haptics` | Vibration der Controller |
| `clickVolume` | Lautstärke des Klickgeräuschs, 0 = aus |
| `mirror` | `true`: Zuschauerfenster „ED Overlay Board - Mirror“ mit Spielbild und Overlay-Fenstern (für OBS) |
| `mirrorWidth` / `mirrorHeight` | Größe des Zuschauerbilds in Pixeln (Standard 1920 x 1080) |
| `mirrorZoom` | 1.0 = so weit wie das Spielbild reicht, größer = kleinerer Ausschnitt (weniger verzerrte Ränder) |
| `onlyInGame` | `true` (Standard): Fenster erst im Spiel (nicht im Hauptmenü / beim Laden); das VR-Menü geht immer |
| `hotkeysOnlyInGame` | `true` (Standard): Tastatur-Hotkeys nur, wenn das Spiel den Fokus hat; `false` = systemweit |
| `headAim` | `true`: mit dem Kopf zielen (Blickmitte), Trigger / Kneifen klickt, Fenster greifen / verschieben weiter mit der Hand |
| `pointerSmoothing` | VR-Zeiger: 0 = roh, 1 = stärkste Glättung + Strahl beim Klicken festhalten (Handtracking: 0.5-0.8) |
| `showSoundVolume` | Lautstärke des Ein-/Ausblendgeräuschs (passend zum Effekt des Fensters), 0 = aus |
| `showSoundOnLook` | `true`: das Geräusch auch beim Erscheinen/Verschwinden durch Hin-/Wegsehen |
| `scaleSpeed` / `pushPullSpeed` | Tempo für Größe ändern bzw. Abstand ändern per Stick |
| `swipeSpeed` | Tempo beim Wisch-Scrollen |
| `lookToShow` / `lookMarginDeg` | Fenster nur beim Hinsehen zeigen / zusätzlicher Winkel um das Fenster |
| `sharpness` | 1.0 = ruhiges Bild, 1.5–2 = schärfer, kann flimmern |
| `menuWidth` | Breite des VR-Menüs in Metern |
| `perShipLayouts` | Position, Größe und Sichtbarkeit der Fenster pro Schiffstyp merken (Standard `true`); gespeichert in `shipLayouts` |

### Fenster (`windows`, max. 15)

| Feld | Bedeutung |
|---|---|
| `name` | Anzeigename, wird von Bindings referenziert |
| `type` | `window`, `images` oder `model` |
| `processName` | (window) Prozessname, z. B. `EDDiscovery.exe`, `EDMarketConnector.exe`, `msedge.exe` |
| `titleContains` | (window) Teil des Fenstertitels (Groß-/Kleinschreibung egal) |
| `titleExcludes` | (window) Fenster mit diesem Text im Titel übergehen (Groß-/Kleinschreibung egal), mehrere mit `;` trennen |
| `hideTitleBar` | (window) nur den Inhaltsbereich zeigen – ohne Titelleiste und Rahmen |
| `trim` | (window) zusätzlich Ränder abschneiden `[links, oben, rechts, unten]` in Pixeln |
| `crop` | (window) Ausschnitt `[x, y, breite, höhe]` in Pixeln, z. B. um Browser-Leisten abzuschneiden |
| `captureCursor` | (window) Mauszeiger mit aufnehmen |
| `forwardClicks` | (window) im VR mit Trigger/Pinch/Stick bedienbar – klicken, ziehen, scrollen (Standard `true`) |
| `forwardClicks` | (images) `false` = das Klemmbrett ignoriert Klicks und Pinch, es wird nicht versehentlich geblättert; Tasten, Joystick und VR-Menü blättern weiterhin (Standard `true`). Mit `locked` lässt es sich auch nicht verschieben |
| `dragScroll` | (window) Halten und Wischen scrollt wie am Touchscreen (Standard `true`) |
| `folder` / `images` | (images) Bilderordner bzw. Dateiliste, relativ zur config.json |
| `model` | (model) `.glb`-Datei: Name aus dem Ordner `models` neben der config.json oder ein mitgeliefertes Modell, z. B. `Roehrenradio.glb` |
| `position` | Meter relativ zur zentrierten Kopfposition: x = rechts, y = oben, −z = vorne |
| `rotation` | Grad: `[Neigung, Drehung, Rollen]` |
| `width` | Breite in Metern (Höhe ergibt sich aus dem Seitenverhältnis) |
| `opacity` | 0.05 – 1.0, das Cockpit scheint durch das Fenster (funktioniert mit jeder Runtime, auch VDXR) |
| `frame` | Kneeboard (`images`): `false` = nacktes Bild ohne Rahmen mit Titel und Seitenzahl |
| `transparent` | `false` = Deckkraft ausgeschaltet (Fenster deckend), umschaltbar mit `toggleTransparency` |
| `tint` | Filterfarbe `[r, g, b]` (0 – 1), wird auf den Inhalt multipliziert; Weiß = unverändert, z. B. `[1.0, 0.62, 0.25]` = Bernstein |
| `brightness` | 0.1 – 1.0, dunkelt den Inhalt zusätzlich ab (funktioniert mit jeder Runtime, auch VDXR) |
| `effect` | Einblendeffekt: `none`, `hologram`, `zoom` oder `tv` (läuft auch beim Ausblenden und beim Hin-/Wegsehen) |
| `visible` | beim Start sichtbar |
| `locked` | Fenster kann nicht gegriffen werden (kein Rahmen; ein Pinch klickt sofort) |
| `lookToShow` | `true` = nur sichtbar und bedienbar, wenn man in seine Richtung schaut; `false` = immer sichtbar (Standard: `settings.lookToShow`, 3D-Modelle: `false`) |

Position, Rotation, Größe, Sichtbarkeit und Seite werden beim Verschieben automatisch zurückgeschrieben.
Das gespiegelte Fenster darf hinter dem Spiel liegen, aber **nicht minimiert** sein.

### Tasten (`bindings`)

| `action` | Wirkung |
|---|---|
| `recenter` | Fenster vor der aktuellen Blickrichtung neu ausrichten |
| `toggleAll` | alle Fenster ein-/ausblenden |
| `toggleWindow` | ein Fenster (`window`) ein-/ausblenden |
| `nextPage` / `prevPage` | Kneeboard-Seite blättern (`window`, leer = alle) |
| `toggleInteraction` | Greifen sperren/entsperren (gegen versehentliches Verschieben) |
| `toggleMenu` | VR-Menü ein-/ausblenden |
| `toggleTransparency` | Deckkraft des Fensters (oder aller Fenster) an/aus |
| `toggleFrame` | Kneeboard-Rahmen (Titelleiste mit Seitenzahl) an/aus |
| `toggleKeyboard` | PC-Tastatur an das zuletzt angeklickte Programmfenster im VR / zurück an das Spiel |
| `openSettings` | Einstellungsfenster am PC öffnen |

- **Tastatur:** `"key": "Ctrl+Alt+Numpad5"` – Modifier `Ctrl`, `Alt`, `Shift`, `Win`; Tasten `A`–`Z`, `0`–`9`,
  `F1`–`F24`, `Numpad0`–`Numpad9`, `NumpadAdd`, `Home`, `End`, `PageUp`, `Insert`, `Pause`, …
  Wirkt, solange das Spiel den Fokus hat; in anderen Programmen funktionieren die Tasten normal. Mit
  `"hotkeysOnlyInGame": false` wirken die Hotkeys systemweit, andere Programme bekommen diese Tasten dann nicht.
- **Joystick:** `"joystick": "<Teil des Gerätenamens>", "button": <Nummer>`. Namen und Nummern anzeigen:
  ```
  EDOverlayBoard.exe --joysticks
  ```
  **Coolie-Hats** (POV) zählen als Tasten 129–132 = oben, rechts, unten, links (zweiter Hat: 133–136, …).
  Die Abfrage ist nicht exklusiv: dieselbe Taste kann in Elite auf *„HMD-Ausrichtung zurücksetzen“* liegen.
  **Kombinationen** auf einem Gerät: `"buttons": [5, 12]` (im Einstellungsfenster: Tasten gleichzeitig halten,
  dann loslassen). Ist eine Taste allein und zusätzlich in einer Kombination belegt, löst sie allein erst beim
  Loslassen aus – und nur, wenn die Kombination dabei nicht benutzt wurde (z. B. Taste 5 als „Umschalttaste“).

## Streamen / Aufnehmen (OBS)

Die Overlay-Fenster sind nicht Teil des Spielbilds: Der Layer übergibt sie der VR-Runtime als eigene
Ebenen, und erst die legt sie im Headset darüber. Deshalb fehlen sie im Spiegelfenster von Elite und in
einer OBS-Aufnahme des Spiels.

Zum Streamen **Einstellungen → Allgemein → Zuschauerfenster** einschalten. Das Fenster
„ED Overlay Board - Mirror“ zeigt das linke Auge mit allen Overlay-Fenstern (wie im Headset, auch VR-Menü
und Zeiger). In OBS eine **Fensteraufnahme** von `[EDOverlayBoard.exe] ED Overlay Board - Mirror` hinzufügen
(Aufnahmemethode „Windows 10“). Das Fenster darf verdeckt, aber nicht minimiert sein. Auflösung und Zoom
stehen in den Einstellungen; Schließen des Fensters schaltet es aus.

## Fehlersuche

- App-Log: `EDOverlayBoard.log` im Datenordner (neben der exe bzw. `%LOCALAPPDATA%\EDOverlayBoard`)
- Layer-Log (im Spiel): `%LOCALAPPDATA%\EDOverlayBoard\layer-<spiel>.log`
- Keine Fenster im Spiel → steht im Layer-Log überhaupt etwas? Wenn nicht, läuft das Spiel nicht über
  OpenXR (OpenComposite prüfen) oder der Layer ist nicht registriert (App einmal starten).
- App und Layer verbinden sich nicht → beide auf derselben Version? Nach einem Update App und Spiel neu starten.
- `cannot open shared texture … different GPU` → App und Spiel laufen auf verschiedenen Grafikkarten
  (Laptop mit iGPU). Die App wechselt selbst auf die Karte des Spiels, die Zeile kann also beim Spielstart einmal
  auftauchen. Bleiben die Fenster weg, beiden in den Windows-Grafikeinstellungen dieselbe GPU zuweisen.
- Scrollen/Klicken kommt in einem Programm nicht an → steht im App-Log „mouse wheel“ bzw. „click at“?
  Läuft das Programm als Administrator, nimmt es keine Eingaben an.

## Selbst bauen

Voraussetzungen: Visual Studio 2022 mit „Desktopentwicklung mit C++“, Windows SDK 10.0.19041+,
CMake ≥ 3.20 (in Visual Studio enthalten).

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

OpenXR-SDK-Header und nlohmann/json werden beim Konfigurieren automatisch (versioniert) geladen.
Ergebnis in `build\bin\Release\`: `EDOverlayBoard.exe`, `EDOverlayBoard_Layer.dll`, `EDOverlayBoard_Layer.json`.

Hinweis: Solange ein OpenXR-Spiel läuft, ist die Layer-DLL gesperrt und kann nicht neu gebaut werden.

**Installer bauen** (benötigt zusätzlich [Inno Setup 6](https://jrsoftware.org/isdl.php)):

```
powershell -ExecutionPolicy Bypass -File installer\build-installer.ps1
```

Ergebnis: `dist\EDOverlayBoard-Setup-<version>.exe`. Ein Git-Tag `v*` lässt die GitHub Action
ein Release mit ZIP und Installer erzeugen. Die Beschreibung kommt aus `release-notes.md` – dort vor dem
Taggen die Notizen zur neuen Version eintragen (Deutsch und Englisch); der Build bricht ab, wenn die Datei
die Version des Tags nicht nennt.

## Projektstruktur

```
src/app/      Begleit-App
  main.cpp                 Kommandozeile, Layer-Registrierung beim Start
  App.*                    Hauptschleife, geteilte Texturen, Aktionen, Speichern
  WindowCaptureSource.*    Fenster spiegeln (Windows.Graphics.Capture), Maus-Eingaben, Wischen
  ImageSource.*            Kneeboard-Bilder (WIC)
  ModelFile.*              liest .glb-Dateien (3D-Modelle)
  ModelSource.*            gibt ein 3D-Modell an den Layer weiter
  HotkeyManager.*          globale Tastatur-Hotkeys
  KeyboardCapture.*        PC-Tastatur ins VR-Fenster (Low-Level-Keyboard-Hook)
  JoystickManager.*        DirectInput-Joystick-Tasten und -Kombinationen
  LayerRegistration.*      OpenXR-Implicit-Layer in HKCU eintragen
  Config.*, D3D.*          config.json, D3D11, Platzhalter-Panels, Filterfarbe (Shader)
  Gui.*                    Einstellungsfenster und VR-Menü (Dear ImGui)
  Sounds.*                 Klick- und Ein-/Ausblendgeräusche
src/starter/  Starter (EDOverlayBoardStarter.exe): VR-Modus / OpenXR-Runtime umstellen, Programmliste, Fenster
src/layer/    OpenXR-API-Layer (DLL)
  Layer.cpp                Loader-Verhandlung, abgefangene OpenXR-Funktionen
  OverlaySession.*         Swapchains, Quad-Layer, Greifen/Skalieren/Zentrieren
  ModelRenderer.*          zeichnet 3D-Modelle für jedes Auge
  Input.*                  eigene Actions (in die Spiel-Bindings eingehängt), Handtracking
src/common/   Ipc.h (Shared-Memory-Protokoll), ModelIpc.h (3D-Modelle), GazeIpc.h / PoseIpc.h (für andere Programme), VrMath.h, Log
resources/    EDOverlayBoard_Layer.json (Layer-Manifest), config.example.json, Icon, models (3D-Radios)
tools/        make_radios.py, make_satcom.py und make_bordfunk.py erzeugen die 3D-Radios (Python mit numpy und Pillow)
installer/    Inno-Setup-Skript und Build-Skript für den Installer
```

## Roadmap

- Vulkan im Layer (für andere Spiele)
- Rechtsklick und Doppelklick in gespiegelten Fenstern
- PDF-Seiten als Kneeboard
- Fenster an Kopf/Hand anheften

## Rechtliches

Lizenz: MIT (siehe [LICENSE](LICENSE)). Verwendet [Dear ImGui](https://github.com/ocornut/imgui) (MIT),
[nlohmann/json](https://github.com/nlohmann/json) (MIT) und die OpenXR-SDK-Header (Apache 2.0).
Elite Dangerous ist eine Marke von Frontier Developments plc. Dieses Projekt ist ein inoffizielles
Fan-Werkzeug und steht in keiner Verbindung zu Frontier Developments, Valve, Khronos oder Virtual Desktop.
Inspiriert von OpenKneeboard, aber eigenständig entwickelt.

Entstanden mit Hilfe von KI: Der Quellcode, die Texte und der Installer wurden zusammen mit
Claude (Anthropic) geschrieben; Idee, Anforderungen, Tests und Veröffentlichung: Reddisch.
