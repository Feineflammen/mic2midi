# Changelog

Firmware (`firmware/`) und Akkordlabor (`app/`).

## Akkordlabor – 2026-12-11
- Neuer Tab **„Gerät“**: Mic2MIDI per USB einstellen (Modus, Tonart, Skala, Einrasten, Rauschsperre, Kanäle), Version anzeigen, Live-Anzeige der gesendeten Noten
- Akkordnamen für Pentatonik, Blues, Ganzton und Vermindert korrigiert (Benennung über Tonklassen, Slash-Akkorde), Vorzeichen richten sich nach dem Modus
- Lernmodus: das gewählte Gerät bleibt ausgewählt, wenn es sich neu verbindet (vorher sprang die Auswahl auf das erste Gerät)

## Firmware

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
