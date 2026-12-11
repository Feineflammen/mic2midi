# Mic2MIDI

Singen, Pfeifen oder ein Instrument ins Mikro, und gleichzeitig kommt MIDI über **USB**, **Bluetooth LE** und **DIN** heraus. Auf Wunsch spielt es dazu Powerchords oder passende Akkorde zur Tonart. Ein ESP32-S3 und ein I2S-Mikrofon für ein paar Euro, ein gedrucktes Gehäuse, fertig.

<p>
  <img src="docs/bilder/mic2midi_deckel.jpg" width="49%" alt="Mic2MIDI mit goldener Folie auf dem Deckel: Schriftzug MIC2 MIDI, Welle und Notenblöcke um das Mikrofonloch, darunter LED-Fenster und Taste">
  <img src="docs/bilder/mic2midi_boden.jpg" width="49%" alt="Gehäuseboden mit laminiertem Kärtchen: LED-Farben der Modi, Bedienung der Taste, daneben die DIN-Buchse">
</p>
<p>
  <img src="docs/bilder/mic2midi.jpg" width="32%" alt="Mic2MIDI ohne Folie: Mikrofonloch, blau leuchtende Status-LED im Mono-Modus, Taste, oben die DIN-Buchse, unten USB-C">
</p>

> Dieses Projekt wurde mit einer KI gebaut. Es kann Fehler enthalten.

## Inhalt

| Ordner | Was |
|---|---|
| `firmware/` | Firmware für den ESP32-S3 (Arduino), dazu PC-Tests und eine Gerätesimulation. Anleitung: [firmware/README.md](firmware/README.md) |
| `app/` | Akkordlabor als einzelne HTML-Datei, mit dem Tab **„Gerät“** zum Einstellen von Mic2MIDI |
| `props/` | Gehäuse zum Drucken (STL), Folien-Motive für den Deckel (SVG) und Kurzanleitungs-Kärtchen für den Boden (PDF). Anleitung: [props/README.md](props/README.md) |
| `docs/` | Bilder |
| `.github/workflows/` | Testet und baut die Firmware bei jeder Änderung automatisch |

## Was es kann

- **Vier Modi**, umschaltbar mit der Taste:
  - **Mono** (LED blau): die gesungene Note, optional mit Pitch Bend
  - **Powerchord** (rot): Grundton, Quinte und Oktave in Gitarrenlage
  - **Grundton-Akkord** (lila): Der gesungene Ton ist der Grundton, die Tonart macht daraus Dur oder Moll
  - **Akkord erkennen** (orange): Gitarre oder Klavier hineinspielen, der erkannte Akkord kommt als MIDI heraus (ca. 150–190 ms Verzögerung)
- **Neuer Anstoß = neue Note**: Zungenstoß oder Silbe schlägt neu an, auch bei gleicher Tonhöhe (Tin Whistle, Flöte, Gesang)
- **Tonart einsingen**: Taste 1 s halten, Grundton singen, loslassen
- **Erkennt** etwa 70 Hz bis 2,5 kHz (C♯2 bis D♯7), von der tiefen Männerstimme bis zum Pfeifen
- **Latenz** im PC-Test: 24–40 ms in der mittleren Stimmlage, ~50 ms bei sehr tiefen Tönen
- **Speichert** alle Einstellungen und läuft danach auch ohne Rechner direkt am Synth

## Hardware

- ESP32-S3 Super Mini
- INMP441 (I2S-Mikrofon)
- DIN-Buchse 5-polig, Widerstände 33 Ω und 10 Ω
- Gehäuse aus `props/`
- Heißkleber, reichlich: Damit werden die Platinen gesichert ([Zusammenbau](props/README.md#zusammenbau))

Verdrahtung und Einstellungen der Arduino IDE: [firmware/README.md](firmware/README.md).

## Firmware ohne Arduino IDE

Jede Änderung an `firmware/` baut GitHub Actions automatisch. Die fertigen Dateien liegen unter **Releases** (rechts auf der Repo-Seite):

- `mic2midi_…_komplett.bin` → mit https://espressif.github.io/esptool-js/ an Adresse **0x0** flashen (Anleitung steht im Release)
- `mic2midi_…_app.bin` → nur die App, Adresse 0x10000

## Einstellen

`app/akkord-klaviatur.html` in Chrome oder Edge öffnen, Tab **„Gerät“**, **Gerät verbinden**. Dort lassen sich Modus, Tonart, Skala, Einrasten, Rauschsperre und MIDI-Kanäle einstellen. Das Protokoll (SysEx) steht in [firmware/README.md](firmware/README.md).

## Für Hersteller

Mic2MIDI darf gebaut und verkauft werden, auch kommerziell. Bedingung ist nur die Namensnennung (siehe Lizenz).

Wer es verkauft, muss vorher die Kennungen in der Firmware ändern. Alle stehen oben in [`Mic2MIDI.ino`](firmware/Mic2MIDI/Mic2MIDI.ino) unter „Kennungen (für Hersteller)“:

| Wert | Standard | Für den Verkauf |
|---|---|---|
| `SYSEX_ID` | `0x7D` | Die MIDI-Spezifikation reserviert `0x7D` für nicht-kommerzielle Zwecke, in verkauften Geräten ist sie nicht erlaubt. Nötig ist eine eigene Hersteller-ID der [MIDI Association](https://midi.org) (kostenpflichtig, jährlich). Eintragen als 1 Byte `{0xNN}` oder 3 Byte `{0x00, 0xNN, 0xNN}`. Dieselbe ID gehört im Akkordlabor in `MFR_ID`, sonst findet der Gerät-Tab das Gerät nicht. |
| `OWN_USB_VID`, `OWN_USB_PID` | Core-Standard | Eigene PID unter der Espressif-VID `0x303A`, kostenlos per Pull Request bei [espressif/usb-pids](https://github.com/espressif/usb-pids). |
| `MANUFACTURER` | `DIY` | Eigener Firmenname, den der Rechner beim USB-Gerät anzeigt. |
| `DEVICE_NAME` | `Mic2MIDI` | Darf so bleiben oder einen eigenen Namen bekommen. |

Für den Verkauf in der EU gelten außerdem die üblichen Herstellerpflichten für Elektronik, zum Beispiel CE-Kennzeichnung, wegen Bluetooth inklusive Funkanlagenrichtlinie (RED). Dazu kommen die WEEE-Registrierung (in Deutschland bei der stiftung ear), die Verpackungsregistrierung (LUCID) und die Produktsicherheitsverordnung (GPSR). Ein ESP32-S3-Modul mit vorhandener Funkzertifizierung macht das deutlich einfacher. Das ist keine Rechtsberatung, bitte selbst prüfen oder prüfen lassen.

## Lizenz

- **Code** (App, Firmware, Skripte): [MIT](LICENSE) · © 2026 Feineflammen. Jeder darf alles damit machen, solange der Copyright-Hinweis erhalten bleibt.
- **3D-Modelle und Folien-Motive** (STL, SVG): [CC BY 4.0](props/LICENSE) · © 2026 Feineflammen. Drucken, teilen, verändern, auch kommerziell, mit Namensnennung. Die Schrift der Folien-Motive ist Inter Display Black (SIL OFL 1.1).
- **Fremde Bestandteile der Firmware:** Der Arduino-Core für ESP32 (Espressif) steht unter LGPL-2.1. Er bringt ESP-IDF und die darin enthaltenen Teile mit (u. a. TinyUSB, Bluetooth-Stack), die unter Apache-2.0 bzw. MIT stehen. Weitere Bibliotheken braucht die Firmware nicht. Der komplette Quellcode und die Build-Anleitung liegen hier im Repo, damit lässt sich die Firmware jederzeit mit geänderten Bibliotheken neu bauen.
- Die Tonhöhenerkennung folgt dem YIN-Verfahren (de Cheveigné & Kawahara, 2002), eigene Umsetzung.

[feineflammen.de](https://feineflammen.de)
