# Mic2MIDI · Gehäuse

Vier Teile, alle als fertige STL-Dateien in diesem Ordner.

![Die vier Teile](bilder/teile.png)

| Datei | Teil | Maße (mm) |
|---|---|---|
| `Gehaeuse_Unterteil.stl` | Unterteil | 64 × 36 × 26 |
| `Gehaeuse_Deckel.stl` | Deckel | 64 × 36 × 19 |
| `Druckstift_BOOT.stl` | Druckstift, führt die BOOT-Taste des ESP32-S3 nach außen | 6,5 × 6,5 × 22 |
| `Lichtleiter_LED.stl` | Lichtleiter für die Status-LED (WS2812 auf dem Board), nur mit klarem Filament sinnvoll | 4,9 × 4,9 × 21,6 |

Alle Dateien sind geschlossen (wasserdicht) und lassen sich direkt slicen.

Im Gehäuse sitzen der ESP32-S3 Super Mini, das INMP441 hinter dem Mikrofonloch und oben die DIN-Buchse (MIDI Out). Unten kommt USB-C heraus. Tipp zum Mikro: Das INMP441 hört durch ein Loch auf der Platinen-Unterseite. Es sollte direkt am Gehäuseloch sitzen, am besten mit einem kleinen Schaumstoff- oder Gummiring dazwischen, damit der Hohlraum nicht mitklingt.

## Zusammenbau

Die Platinen werden nicht verschraubt, sondern mit **reichlich Heißkleber** gesichert, ruhig mit Unmengen. Das hält, dämpft und isoliert.

Dabei freihalten:

- **Mikrofonloch:** Das INMP441 hört durch ein Loch auf der Platinen-Unterseite. Nur am Rand der Platine kleben, nichts in oder über das Loch, sonst ist das Mikro taub
- **BOOT-Taste und Druckstift:** Der Druckstift muss frei laufen. Kein Kleber an Taste oder Stift
- **Lichtleiter:** Wenn du den gedruckten Lichtleiter nimmst, keinen Kleber davor, das trübt das Licht
- **USB-C:** Den ESP32 erst an der Gehäuseöffnung ausrichten (Kabel einstecken hilft), dann kleben

**Auseinanderbauen:** Heißkleber lässt sich mit Isopropanol lösen. Ein paar Tropfen an den Rand der Klebestelle geben, kurz einwirken lassen. Der Alkohol kriecht unter den Kleber, und der lässt sich dann von Platine und Gehäuse abziehen. Vorher USB abziehen, Isopropanol ist brennbar, und vor dem Wiedereinstecken alles vollständig trocknen lassen.

**LED-Fenster aus Heißkleber** (wenn kein klares Filament da ist, so ist das Gerät auf dem Foto gebaut): Statt des Lichtleiters einen Tropfen Heißkleber **von außen** in das LED-Loch geben und den Deckel sofort mit der Oberseite auf eine Silikonmatte drücken, bis der Kleber fest ist. Von innen müsste man den ganzen Schacht vollfüllen. So wird das Fenster plan mit der Oberfläche, und die LED leuchtet den Klebepfropfen von hinten aus. Für normale Räume ist das hell genug.

## Kurzanleitung für den Boden

Ein laminiertes Kärtchen auf dem Gehäuseboden erklärt LED-Farben und Taste. Dateien in `kaertchen/`:

<img src="../docs/bilder/mic2midi_boden.jpg" width="50%" alt="Laminiertes Kärtchen auf dem Gehäuseboden">

- `Mic2MIDI_Kurzanleitung_A4.pdf`: 12 Kärtchen auf A4, zum Drucken in Farbe mit **„Tatsächliche Größe“ / 100 %**
- `Mic2MIDI_Kurzanleitung_A4.png`: dasselbe Blatt als A4-Bild (300 dpi), für Handys, die PDFs nur auf Seitengröße drucken
- `kurzanleitung.html`: Vorlage zum Ändern. Im Browser öffnen und als PDF drucken (Ränder: keine, Hintergrundgrafiken: an)

Kärtchen außen am Rahmen ausschneiden (54 × 26 mm), laminieren, mit ca. 2 mm Folienrand zuschneiden (≈ 58 × 30 mm) und auf den Boden kleben. Die Bodenfläche ist 59 × 31 mm groß. Den 50-mm-Kontrollbalken auf dem Blatt nachmessen. Ein paar Prozent kleiner, wie beim Druck vom Handy üblich, schadet nicht.

## Folie für den Deckel

Drei Motive zum Plotten auf Klebefolie, in `folie/`. Verwendet wird **Variante 2 (Negativ)**, hier in Gold:

<img src="../docs/bilder/mic2midi_deckel.jpg" width="50%" alt="Deckel mit goldener Negativ-Folie">

![Die drei Folien-Motive auf dem Deckel](folie/vorschau.png)

| Datei | Motiv | Entgittern |
|---|---|---|
| `Mic2MIDI_Deckel_2_Negativ.svg` | **verwendet:** Folie deckt die ganze Oberseite, „MIC2 / MIDI“, Welle, Mikro, Notenblöcke, LED und Taste sind ausgeschnitten | 14 Ausschnitte, fallen einfach heraus |
| `Mic2MIDI_Deckel_1_Welle.svg` | Rahmen, Schriftzug auf Balken, Welle → Mikro → Notenblöcke | 9 Innenstücke |
| `Mic2MIDI_Deckel_3_Schalltrichter.svg` | Schallbögen ums Mikro, Schriftzug im Bogen | 6 Innenstücke |

- Jedes Motiv ist **ein zusammenhängendes Teil**, nirgends dünner als 0,8 mm, und lässt Mikro, LED, Taste und den Rand frei
- Maßstab **1:1 in mm**, 36 × 64 mm = Deckel von außen. Das Motiv sitzt also schon an der richtigen Stelle. Nach dem Import kontrollieren, ob die Software 36 × 64 mm anzeigt (Silhouette Studio skaliert SVGs manchmal)
- Hochformat: DIN-Buchse oben, USB unten. **Nicht spiegeln** (normale Klebefolie)
- Beim Negativ hat das D einen kleinen Schablonen-Steg, damit sein Innenteil nicht herausfällt

Die Motive erzeugt `folie/deckel_svg.py` aus den Deckelmaßen (Lochpositionen aus `Gehaeuse_Deckel.stl`). Das Skript prüft dabei jedes Motiv automatisch. Bei geändertem Gehäuse oben im Skript die Maße anpassen und neu erzeugen:

```
cd props/folie
pip install fonttools shapely matplotlib
python3 deckel_svg.py Pfad/zu/InterDisplay-Black.otf
python3 vorschau.py ohne-rot vorschau.png
```

## Lizenz

Lizenz: [CC BY 4.0](LICENSE) · © 2026 Feineflammen. Schrift der Folien-Motive: Inter Display Black (SIL OFL 1.1).
