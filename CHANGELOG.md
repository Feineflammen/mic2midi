# Changelog

Firmware (`firmware/`) und Akkordlabor (`app/`).

## Akkordlabor – 2026-12-11 (4)
- Gerät-Tab: Link zum Repo (Bauanleitung, Firmware, Gehäuse)
- Hersteller-ID des SysEx-Protokolls steht als `MFR_ID` oben im Skript, 1 oder 3 Byte (für Hersteller, siehe README)

## Akkordlabor – 2026-12-11 (3)
- Gerät-Tab: vierter Modus „Akkord erkennen“ (ab Firmware 0.7.0, sonst ausgeblendet), auf dem Handy als 2 × 2
- Live-Anzeige benennt mehrere gleichzeitige Töne als Akkord (z. B. „Am“, „Cmaj7“)

## Akkordlabor – 2026-12-11 (2)
- Gerät-Tab: Schalter „Neuer Anstoß = neue Note“ (ab Firmware 0.6.0, bei älterer Firmware ausgeblendet)

## Akkordlabor – 2026-12-11
- Neuer Tab **„Gerät“**: Mic2MIDI per USB einstellen (Modus, Tonart, Skala, Einrasten, Rauschsperre, Kanäle), Version anzeigen, Live-Anzeige der gesendeten Noten
- Akkordnamen für Pentatonik, Blues, Ganzton und Vermindert korrigiert (Benennung über Tonklassen, Slash-Akkorde), Vorzeichen richten sich nach dem Modus
- Lernmodus: das gewählte Gerät bleibt ausgewählt, wenn es sich neu verbindet (vorher sprang die Auswahl auf das erste Gerät)

## Firmware

### 0.7.1 – 2026-12-11
- Kennungen für Hersteller oben im Sketch: `SYSEX_ID` (1 oder 3 Byte), `OWN_USB_VID`, `OWN_USB_PID`, `MANUFACTURER`
- Mit den Standardwerten verhält sich das Gerät genau wie 0.7.0
- Geprüft in der Gerätesimulation auch mit 3-Byte-ID (Antworten richtig, fremde IDs ignoriert)

### 0.7.0 – 2026-12-11
- **Neuer Modus „Akkord erkennen“** (LED orange): Hineingespielte Akkorde von Gitarre, Klavier o. Ä. werden erkannt und als MIDI-Akkord gespielt
  - FFT über 256 ms, Spektralspitzen → 12 Tonklassen (Chroma), Abgleich mit Vorlagen, die die Obertöne echter Instrumente enthalten
  - Dur, Moll, 7, maj7, m7, sus2, sus4, dim, aug, 5; Einzeltöne ergeben keinen Akkord
  - Basston entscheidet bei gleichen Tönen (Am7/C6, Dsus4/Gsus2, Cmaj7/Em), Akkorde der Tonart leicht bevorzugt
  - Wartet nach dem Anschlag, bis das Messfenster den neuen Klang enthält; kein Flattern beim Ausklingen
  - Im PC-Test: 32/32 Grundakkorde, 13/13 nicht zum Abstimmen benutzte Akkorde, robust gegen Verstimmung (±25 Cent), Rauschen und leisen Anschlag; Verzögerung 150–185 ms
- Taste schaltet jetzt durch vier Modi; SysEx `02 03` wählt den neuen Modus
- `chord.h` (plattformunabhängig), Test `chord_test`, Gerätesimulation spielt Am in den Erkennungsmodus

### 0.6.1 – 2026-12-11
Nach der zweiten Tin-Whistle-Aufnahme (Auld Lang Syne):
- Keine Geisternoten mehr beim Anstoßen auf einen **anderen** Ton: Die Finger wechseln oft 20–40 ms nach der Zunge. Bleibt die Tonhöhe nach einem Anstoß gleich, wartet das Gerät jetzt 56 ms, ob sie sich noch ändert. Tonwechsel kommen weiter sofort
- Kein doppelter Anschlag mehr durch das „Chiff“ beim Ansprechen der Flöte: Nach jedem Notenstart werden 64 ms lang keine weiteren Anstöße gewertet
- Ein wiederholter gleicher Ton kommt dadurch etwas später (56 ms nach dem Anstoß)
- Neue Tests: Finger nach der Zunge (15–40 ms), Nachhall in der Lücke, Flöten-Chiff

### 0.6.0 – 2026-12-11
- **Anstoß-Erkennung**: Zungenstoß, neue Silbe oder kurze Pause (ab ~5 ms) schlägt die Note neu an, auch bei gleicher Tonhöhe. Vorher wurden z. B. drei gestoßene G auf der Tin Whistle zu einem langen G
- Ohne Pause reicht ein Lautstärke-Einbruch von ~10–12 dB mit Wiederanstieg; Tremolo bis ±6 dB und Ausklingen lösen nichts aus
- Im Grundton-Akkord-Modus wird beim Anstoß der ganze Akkord neu angeschlagen
- SysEx `06`: Anstoß-Erkennung an/aus; Einstellungs-Antwort `10` hat ein Byte mehr (`retrig`)
- PC-Test prüft Zungenstoß, Silben, Tremolo, Ausklingen

### 0.5.0 – 2026-12-11
- Akkordmodus neu: **Grundton-Akkord**. Der gesungene Ton ist der Grundton, die Tonart bestimmt die Akkordart. Kein Raten und keine Wartezeit mehr (vorher +128 ms)
- Latenz deutlich kürzer: 8-ms-Schritte, Analyse des neuesten Signalstücks, mehrstufige Tonerkennung (kurzes Fenster für hohe Töne). Mittlere Stimmlage 24–40 ms statt 54–70 ms
- Taste: 1 s halten = Tonart einsingen, 4 s halten = Bluetooth-Kopplung
- SysEx: Einstellungen abfragen (`10`), MIDI-Kanäle setzen (`05`), Rückmeldung nach jeder Änderung
- MIDI-Kanäle werden gespeichert
- Analysekette als Klasse `Analyzer` (dsp.h), gemeinsam für Firmware und PC-Tests; PC-Test misst die Latenz

### 0.4.1 – 2026-12-11
- Fix: Töne ab C6 (über 1 kHz) wurden eine Oktave zu tief erkannt. Obergrenze jetzt 2,5 kHz (D#7)
- Host-Test prüft jetzt auch C6–D7 und erzeugt realistischere Testsignale

### 0.4.0 – 2026-12-11
- USB-MIDI-Gerät heißt jetzt „Mic2MIDI“ statt „TinyUSB MIDI“
- Empfehlung USB CDC On Boot: Disabled (mit CDC wurde MIDI unter Windows nicht erkannt)
- Debugmodus `DEBUG_TIMING`: Rechenzeit (CC 102) und Erkennungsverzögerung (CC 103) auf Kanal 16
- SysEx `7F`: Versionsabfrage
- Versionsnummer `FW_VERSION`, wird beim Start ausgegeben

### 0.3.0
- Bluetooth wählt automatisch die passende Bibliothek: Core 4.x `BLE.h`, Core 3.x `BLEDevice.h`

### 0.2.0
- Bluetooth umschaltbar (`BLE_STACK`), NimBLE-Arduino als Option

### 0.1.0
- Erste Fassung: INMP441 per I2S, YIN-Tonhöhe, Modi Mono / Powerchord / Akkord,
  USB-, BLE- und DIN-MIDI, BOOT-Taste, WS2812-Status-LED, SysEx-Konfiguration
