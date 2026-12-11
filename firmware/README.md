# Mic2MIDI · Firmware

Firmware für den ESP32-S3 Super Mini mit INMP441. Aktuelle Version: siehe `FW_VERSION` in [Mic2MIDI/Mic2MIDI.ino](Mic2MIDI/Mic2MIDI.ino) und [CHANGELOG.md](../CHANGELOG.md).

## Verdrahtung

| INMP441 | ESP32-S3 Super Mini |
|---|---|
| VDD | 3V3 |
| GND | GND |
| L/R | GND (linker Kanal) |
| SCK | GPIO 4 |
| WS  | GPIO 5 |
| SD  | GPIO 6 |

| DIN-Buchse (MIDI Out) | Verbindung |
|---|---|
| Pin 4 | 33 Ω → 3V3 |
| Pin 5 | 10 Ω → GPIO 7 |
| Pin 2 | GND |

Als Taste dient die BOOT-Taste (GPIO 0), als LED die WS2812 auf dem Board (GPIO 48). Pins lassen sich oben in `Mic2MIDI/Mic2MIDI.ino` ändern.

## Arduino IDE

- Bluetooth wird automatisch passend zum Core gewählt (4.x: `BLE.h`, 3.x: `BLEDevice.h`). Ganz oben in `Mic2MIDI.ino` lässt sich `BLE_STACK` erzwingen: 3 = Core 4.x, 2 = NimBLE-Arduino, 1 = Core 3.x, 0 = ohne Bluetooth
- Entwickelt und auf der Hardware getestet mit Core 4.0.0. Core 3.3.x sollte ebenfalls gehen
- ESP32-Boardpaket 3.x oder 4.x, Board **ESP32S3 Dev Module**
- **USB Mode: USB-OTG (TinyUSB)**: wichtig, sonst gibt es kein USB-MIDI
- **USB CDC On Boot: Disabled**: mit „Enabled“ hat Windows das MIDI-Gerät nicht erkannt
- Partition Scheme: Huge APP (3MB No OTA/1MB SPIFFS)
- Flash Size: 4MB

Den Ordner `Mic2MIDI/` in der Arduino IDE öffnen (Datei → Öffnen → `Mic2MIDI.ino`). Keine zusätzlichen Bibliotheken nötig.

Zum Hochladen: BOOT gedrückt halten, RESET drücken, BOOT loslassen. Nach dem Hochladen einmal RESET drücken. Im MIDI-Gerätemenü heißt das Gerät „Mic2MIDI“.

## Bedienung

| Taste | Wirkung | LED |
|---|---|---|
| kurz | nächster Modus | blau = Mono, rot = Powerchord, lila = Grundton-Akkord, orange = Akkord erkennen |
| doppelt | Einrasten auf die Skala an/aus | grün = an, gelb = aus |
| halten (1 s) | Tonart einsingen: Grundton singen, dann loslassen | weiß, kurz grün bei erkanntem Ton |
| halten (4 s) | beim Loslassen Bluetooth 60 s auffindbar | cyan |

Jede gesendete MIDI-Nachricht blitzt weiß. Nach dem Einschalten ist Bluetooth 60 s auffindbar, nach einem Verbindungsabbruch ebenfalls. Bequemer stellt man alles im Akkordlabor im Tab **„Gerät“** ein (per USB). Das Gerät speichert die Einstellungen dauerhaft und läuft danach auch ohne Rechner.

**Modi**

- **Mono**: die gesungene Note, optional mit Pitch Bend
- **Powerchord**: Grundton, Quinte und Oktave in Gitarrenlage (ab tiefem E)
- **Grundton-Akkord**: Der gesungene Ton ist der Grundton, die Tonart bestimmt Dur oder Moll. In E-Moll wird aus E ein Em, aus G ein G-Dur, aus A ein Am. Töne außerhalb der Skala werden zum Powerchord. Gemeinsame Töne klingen bei Wechseln weiter
- **Akkord erkennen** (ab 0.7.0): Für hineingespielte Akkorde, z. B. von Gitarre oder Klavier. Das Gerät erkennt den Akkord und spielt ihn als MIDI-Akkord in Gitarrenlage. Erkannt werden Dur, Moll, 7, maj7, m7, sus2, sus4, dim, aug und Powerchords (5). Der Basston entscheidet bei gleichen Tönen, z. B. Am7 statt C6. Akkorde aus der eingestellten Tonart werden leicht bevorzugt. Einzelne Töne ergeben keinen Akkord. Verzögerung ca. 150–190 ms nach dem Anschlag, weil für tiefe Töne ein langes Messfenster nötig ist: gut für Begleitung, nicht für schnelle Riffs. Bei langsamem Strum erscheint kurz zuerst Grundton + Quinte, dann der volle Akkord

**Neuer Anstoß = neue Note** (Standard: an): Ein Zungenstoß, eine neue Silbe oder eine kurze Pause ab ~5 ms schlägt die Note neu an, auch wenn die Tonhöhe gleich bleibt. Ohne Pause reicht ein Lautstärke-Einbruch von etwa 10–12 dB. Vibrato und Tremolo bis ±6 dB lösen nichts aus. Bleibt die Tonhöhe nach dem Anstoß gleich, kommt die neue Note nach 56 ms, weil die Finger oft kurz nach der Zunge wechseln. Ein Wechsel auf einen anderen Ton kommt sofort. Abschaltbar im Gerät-Tab.

Voreinstellung: E-Moll-Pentatonik, MIDI-Kanal 1.

**Latenz** (Ton beginnt bis Note-On, gemessen im PC-Test): ca. 16–32 ms ab A4 aufwärts, 32–40 ms im mittleren Stimmbereich, ~50 ms bei sehr tiefen Tönen (E2). Dazu kommen ~8 ms I2S-Puffer.

## SysEx-Steuerung (über USB)

`F0 7D 4D 32 <cmd> <daten> F7`

`7D` ist die Hersteller-ID für Eigenbau. Für verkaufte Geräte wird sie in `SYSEX_ID` durch eine eigene ersetzt (1 oder 3 Byte), siehe „Für Hersteller“ in der [Haupt-README](../README.md#für-hersteller).

| cmd | Daten | Bedeutung |
|---|---|---|
| 01 | key scale snap | Tonart 0–11, Skala 0–14 (Reihenfolge wie im Akkordlabor), Einrasten 0/1 |
| 02 | mode | 0 Mono, 1 Powerchord, 2 Grundton-Akkord, 3 Akkord erkennen (ab 0.7.0) |
| 03 | gate | Rauschsperre, z. B. 50 = −50 dBFS |
| 04 | melody bend | Melodie im Akkordmodus 0/1, Pitch Bend 0/1 |
| 05 | melodyCh chordCh | MIDI-Kanäle 1–16 |
| 06 | retrig | Neuer Anstoß = neue Note 0/1 |
| 10 | – | Einstellungen abfragen |
| 7F | – | Version abfragen |

Das Gerät antwortet nach jeder Änderung, auch per Taste, und auf Anfrage mit
`F0 7D 4D 32 10 key scale snap mode melody bend gate melodyCh chordCh retrig F7` (`retrig` ab 0.6.0),
auf `7F` mit `F0 7D 4D 32 7F major minor patch F7`.

Beispiel A-Blues mit Einrasten: `F0 7D 4D 32 01 09 0B 01 F7`

## Latenz messen (Debugmodus)

In `Mic2MIDI.ino` `#define DEBUG_TIMING 1` setzen. Das Gerät sendet dann auf MIDI-Kanal 16:

- **CC 102**: maximale Rechenzeit pro Analyse-Schritt in 0,1 ms, alle 500 ms. Das Budget sind 8 ms (Wert 80). Werte deutlich darunter heißen, dass die CPU keine Bremse ist
- **CC 103**: Zeit vom Toneinsatz bis zum Note-On in ms. Dazu kommen noch ~8 ms I2S-Puffer

Zum Gegenprüfen in der DAW Audio vom Mikro und MIDI gleichzeitig aufnehmen und den Abstand ablesen.

## Test auf dem PC

Die Signal- und Musiklogik (`dsp.h`, `music.h`) ist plattformunabhängig. Zwei Tests laufen ohne Hardware, nur mit `g++`:

```
cd firmware
./test/run_tests.sh
```

- **host_test**: Tonhöhe (82 Hz bis 2,3 kHz, auch mit starken Obertönen), Latenz je Tonlage, Modi, Akkordwahl, Anstoß-Erkennung (Zungenstoß, Silben, Tremolo, Ausklingen), Stille
- **chord_test**: Akkorderkennung mit künstlich angeschlagenen Gitarren- und Klavierakkorden: 16 Grundakkorde, Akkordfolge, verstimmt, verrauscht, leise, langsamer Strum und 13 Akkorde, die nicht zum Abstimmen benutzt wurden
- **Gerätesimulation** (`test/sim/`): die komplette Firmware mit nachgebautem Mikro, Taste und USB-MIDI. Prüft das SysEx-Protokoll, Grundton-Akkorde, das Einsingen der Tonart und den Moduswechsel per Taste

GitHub Actions führt beide Tests bei jeder Änderung aus und kompiliert die Firmware für den ESP32-S3.
