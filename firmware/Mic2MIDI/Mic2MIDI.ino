// Mic2MIDI – ESP32-S3 Super Mini + INMP441
#define FW_VERSION "0.7.1"   // Änderungen: siehe CHANGELOG.md
// Singen/Pfeifen/Instrument -> MIDI über USB, Bluetooth LE und DIN gleichzeitig.
//
// Arduino IDE: Board "ESP32S3 Dev Module", ESP32-Core 3.x
//   USB Mode: "USB-OTG (TinyUSB)"     <- wichtig, sonst kein USB-MIDI
//   USB CDC On Boot: "Disabled"       (mit "Enabled" erkennt Windows das MIDI-Gerät nicht zuverlässig)
//   Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"
//
// Taste (BOOT-Taste auf dem Board, GPIO0):
//   kurz            -> nächster Modus: Mono (blau) -> Powerchord (rot) -> Grundton-Akkord (lila)
//                      -> Akkord erkennen (orange, für hineingespielte Akkorde von Gitarre/Klavier)
//   doppelt         -> Einrasten auf die Skala an/aus (grün = an, gelb = aus)
//   halten (1 s)    -> LED weiß: Grundton der Tonart singen, loslassen = übernehmen
//   halten (4 s)    -> LED cyan: loslassen = Bluetooth 60 s auffindbar
// Alle Einstellungen lassen sich auch per USB-SysEx setzen (Akkordlabor, Tab "Gerät").

#include <Arduino.h>
#include <Preferences.h>
#include "driver/i2s_std.h"
#include "USB.h"
#include "USBMIDI.h"

// ------------------------------------------------------- Bluetooth wählen
// Standard: automatisch passend zum ESP32-Core (4.x -> neue BLE.h, 3.x -> BLEDevice.h).
// Zum Erzwingen die Zeile einkommentieren:
//   3 = BLE aus Core 4.x   2 = NimBLE-Arduino (Bibliothek)   1 = BLE aus Core 3.x   0 = aus
// #define BLE_STACK 0
#ifndef BLE_STACK
  #if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(4, 0, 0)
    #define BLE_STACK 3
  #else
    #define BLE_STACK 1
  #endif
#endif

#if BLE_STACK == 3
  #include <BLE.h>
#elif BLE_STACK == 2
  #include <NimBLEDevice.h>
#elif BLE_STACK == 1
  #include <BLEDevice.h>
  #include <BLEServer.h>
  #include <BLE2902.h>
#endif

#include "dsp.h"
#include "music.h"
#include "chord.h"

using namespace m2m;

// ------------------------------------------------------------------ Pins
constexpr int PIN_I2S_SCK = 4;   // INMP441 SCK
constexpr int PIN_I2S_WS  = 5;   // INMP441 WS
constexpr int PIN_I2S_SD  = 6;   // INMP441 SD   (L/R an GND, VDD an 3V3)
constexpr int PIN_MIDI_TX = 7;   // -> 10 Ω -> DIN Pin 5   (DIN Pin 4 -> 33 Ω -> 3V3, Pin 2 -> GND)
constexpr int PIN_BUTTON  = 0;   // BOOT-Taste
constexpr int PIN_LED     = 48;  // WS2812 auf dem Board

constexpr bool ENABLE_USB = true;
constexpr bool ENABLE_BLE = BLE_STACK != 0;
constexpr bool ENABLE_DIN = true;
constexpr char DEVICE_NAME[] = "Mic2MIDI";

// ------------------------------------------------- Kennungen (für Hersteller)
// Für Eigenbau so lassen. Wer Mic2MIDI verkauft, trägt hier eigene Nummern ein
// (siehe README, Abschnitt „Für Hersteller“):
//   SYSEX_ID  0x7D ist laut MIDI-Spezifikation nur für nicht-kommerzielle Nutzung.
//             Eigene Hersteller-ID der MIDI Association: 1 Byte {0xNN} oder
//             3 Byte {0x00, 0xNN, 0xNN}. Im Akkordlabor (MFR_ID) gleich eintragen.
//   OWN_USB_VID / OWN_USB_PID  0 = Standard des Arduino-Cores. Eigene PID unter der
//             Espressif-VID 0x303A gibt es kostenlos: github.com/espressif/usb-pids
//   MANUFACTURER  Herstellername, den der Rechner beim USB-Gerät anzeigt.
constexpr uint8_t  SYSEX_ID[]     = {0x7D};
constexpr uint16_t OWN_USB_VID    = 0;
constexpr uint16_t OWN_USB_PID    = 0;
constexpr char     MANUFACTURER[] = "DIY";

// Debugmodus: misst Rechenzeit und Erkennungsverzögerung und sendet sie als
// Controller auf MIDI-Kanal 16 (im MIDI-Monitor der DAW ablesbar):
//   CC 102 = maximale Rechenzeit pro Analyse-Schritt in 0,1 ms (alle 500 ms)
//   CC 103 = Verzögerung von "Ton beginnt" bis Note-On in ms (bei jeder neuen Note)
#define DEBUG_TIMING 0
constexpr uint32_t BLE_PAIR_WINDOW_MS = 60000;

// --------------------------------------------------------------- Globals
static i2s_chan_handle_t rxChan = nullptr;
static int32_t rawBuf[HOP];
static float   hopBuf[HOP];
static Analyzer analyzer;
static Preferences prefs;
static USBMIDI usbMidi(DEVICE_NAME);

// ---------------------------------------------------------------- BLE MIDI
#define BLE_MIDI_SERVICE "03b80e5a-ede8-4b33-a751-6ce34ec4c700"
#define BLE_MIDI_CHAR    "7772e5db-3868-4112-a1a9-f2669d106bf3"
static volatile bool bleConnected = false;
static volatile bool bleJustDisconnected = false;
static uint32_t bleAdvertUntil = 0;
static uint8_t blePkt[20];
static int bleLen = 0;

#if BLE_STACK == 3   // ------------------------------- ESP32-Core 4.x (BLE.h)
static BLEServer bleServer;
static BLECharacteristic bleChar;
static volatile uint16_t bleConnHandle = 0xFFFF;

static void bleAdvStart() { BLE.startAdvertising(); }
static void bleAdvStop()  { BLE.stopAdvertising(); }
static void bleDisconnect() { if (bleConnected) bleServer.disconnect(bleConnHandle); }
static void bleNotify(const uint8_t* d, int n) { bleChar.setValue(d, (size_t)n); bleChar.notify(); }
static void bleSetup() {
  BLE.begin(DEVICE_NAME);
  bleServer = BLE.createServer();
  bleServer.onConnect([](BLEServer&, const BLEConnInfo& conn) {
    bleConnHandle = conn.getHandle(); bleConnected = true;
  });
  bleServer.onDisconnect([](BLEServer&, const BLEConnInfo&, uint8_t) {
    bleConnHandle = 0xFFFF; bleConnected = false; bleJustDisconnected = true;
  });
  BLEService svc = bleServer.createService(BLEUUID(BLE_MIDI_SERVICE));
  bleChar = svc.createCharacteristic(BLEUUID(BLE_MIDI_CHAR),
      BLEProperty::Read | BLEProperty::WriteNR | BLEProperty::Notify,
      BLEPermission::ReadWriteOpen);
  bleServer.start();
  BLEAdvertising adv = BLE.getAdvertising();
  adv.addServiceUUID(BLEUUID(BLE_MIDI_SERVICE));
  adv.setName(DEVICE_NAME);
}

#elif BLE_STACK == 2   // ----------------------------- NimBLE-Arduino (2.x)
static NimBLEServer* bleServer = nullptr;
static NimBLECharacteristic* bleChar = nullptr;
static uint16_t bleConnHandle = 0;

class ServerCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, NimBLEConnInfo& info) override {
    bleConnHandle = info.getConnHandle(); bleConnected = true;
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo&, int) override {
    bleConnected = false; bleJustDisconnected = true;
  }
};
static void bleAdvStart() { NimBLEDevice::getAdvertising()->start(); }
static void bleAdvStop()  { NimBLEDevice::getAdvertising()->stop(); }
static void bleDisconnect() { if (bleServer && bleConnected) bleServer->disconnect(bleConnHandle); }
static void bleNotify(const uint8_t* d, int n) { bleChar->setValue(d, n); bleChar->notify(); }
static void bleSetup() {
  NimBLEDevice::init(DEVICE_NAME);
  bleServer = NimBLEDevice::createServer();
  bleServer->setCallbacks(new ServerCb());
  NimBLEService* svc = bleServer->createService(BLE_MIDI_SERVICE);
  bleChar = svc->createCharacteristic(BLE_MIDI_CHAR,
      NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::NOTIFY);
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_MIDI_SERVICE);
  adv->setName(DEVICE_NAME);
  adv->enableScanResponse(true);
}

#elif BLE_STACK == 1  // ------------------------------ BLE aus dem ESP32-Core
static BLEServer* bleServer = nullptr;
static BLECharacteristic* bleChar = nullptr;

class ServerCb : public BLEServerCallbacks {
  void onConnect(BLEServer*) override { bleConnected = true; }
  void onDisconnect(BLEServer*) override { bleConnected = false; bleJustDisconnected = true; }
};
static void bleAdvStart() { BLEDevice::getAdvertising()->start(); }
static void bleAdvStop()  { BLEDevice::getAdvertising()->stop(); }
static void bleDisconnect() { if (bleServer && bleConnected) bleServer->disconnect(bleServer->getConnId()); }
static void bleNotify(const uint8_t* d, int n) { bleChar->setValue((uint8_t*)d, n); bleChar->notify(); }
static void bleSetup() {
  BLEDevice::init(DEVICE_NAME);
  bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new ServerCb());
  BLEService* svc = bleServer->createService(BLE_MIDI_SERVICE);
  bleChar = svc->createCharacteristic(BLE_MIDI_CHAR,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE_NR |
      BLECharacteristic::PROPERTY_NOTIFY);
  bleChar->addDescriptor(new BLE2902());
  svc->start();
  BLEAdvertising* adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_MIDI_SERVICE);
  adv->setScanResponse(true);
}

#else                 // ------------------------------ ohne Bluetooth
static void bleAdvStart() {}
static void bleAdvStop() {}
static void bleDisconnect() {}
static void bleNotify(const uint8_t*, int) {}
static void bleSetup() {}
#endif

static void bleStartAdvertising() {
  if (!ENABLE_BLE) return;
  bleAdvStart();
  bleAdvertUntil = millis() + BLE_PAIR_WINDOW_MS;
}
static void bleStopAdvertising() {
  if (!ENABLE_BLE) return;
  bleAdvStop();
  bleAdvertUntil = 0;
}

// BLE-MIDI-Paket: [Header][Zeit][Status][D1][D2][Zeit][Status]... max 20 Byte
static void bleFlush() {
  if (bleLen > 1 && bleConnected) bleNotify(blePkt, bleLen);
  bleLen = 0;
}
static void bleQueue(uint8_t s, uint8_t d1, uint8_t d2) {
  if (!ENABLE_BLE || !bleConnected) return;
  uint16_t ts = millis() & 0x1FFF;
  if (bleLen + 4 > (int)sizeof(blePkt)) bleFlush();
  if (bleLen == 0) blePkt[bleLen++] = 0x80 | ((ts >> 7) & 0x3F);
  blePkt[bleLen++] = 0x80 | (ts & 0x7F);
  blePkt[bleLen++] = s; blePkt[bleLen++] = d1; blePkt[bleLen++] = d2;
}

// ---------------------------------------------------------------- LED
static uint32_t flashUntil = 0, noticeUntil = 0;
static uint8_t noticeR, noticeG, noticeB;
static uint32_t lastColor = 0xFFFFFFFF;

static void ledWrite(uint8_t r, uint8_t g, uint8_t b) {
  uint32_t c = (r << 16) | (g << 8) | b;
  if (c == lastColor) return;
  lastColor = c;
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  rgbLedWrite(PIN_LED, r, g, b);
#else
  neopixelWrite(PIN_LED, r, g, b);
#endif
}
static void ledNotice(uint8_t r, uint8_t g, uint8_t b, uint32_t ms) {
  noticeR = r; noticeG = g; noticeB = b; noticeUntil = millis() + ms;
}

// --------------------------------------------------------------- MIDI out
class MultiSink : public MidiSink {
 public:
  void send(uint8_t s, uint8_t d1, uint8_t d2) {
    if (ENABLE_USB) {
      midiEventPacket_t p = {(uint8_t)(s >> 4), s, d1, d2};  // Kabel 0, CIN = Statusnibble
      usbMidi.writePacket(&p);
    }
    if (ENABLE_DIN) { uint8_t b[3] = {s, d1, d2}; Serial1.write(b, 3); }
    bleQueue(s, d1, d2);
    flashUntil = millis() + 30;
  }
  void cc(uint8_t ch, uint8_t num, uint8_t val) { send(0xB0 | ((ch - 1) & 15), num & 127, val & 127); }
  void noteOn(uint8_t ch, uint8_t n, uint8_t v) override {
    send(0x90 | ((ch - 1) & 15), n & 127, v & 127);
    if (DEBUG_TIMING && onsetAtMs) {          // erste Note nach Stille
      uint32_t d = millis() - onsetAtMs;
      onsetAtMs = 0;
      cc(16, 103, d > 127 ? 127 : d);
    }
  }
  uint32_t onsetAtMs = 0;
  void noteOff(uint8_t ch, uint8_t n) override { send(0x80 | ((ch - 1) & 15), n & 127, 0); }
  void pitchBend(uint8_t ch, int v) override {
    uint16_t u = (uint16_t)(v + 8192);
    send(0xE0 | ((ch - 1) & 15), u & 127, (u >> 7) & 127);
  }
};
static MultiSink sink;
static Engine engine(sink);
static ChordDetector chordDet;
static ChordPlayer chordPlayer(sink);

static void allNotesOff() { engine.allOff(); chordPlayer.allOff(); }
static void setMode(Mode m) {
  allNotesOff();
  chordDet.reset();
  engine.setMode(m);
}

// ------------------------------------------------------------ Einstellungen
static void saveConfig() {
  prefs.putUChar("key", engine.cfg.key);
  prefs.putUChar("scale", engine.cfg.scale);
  prefs.putBool("snap", engine.cfg.snap);
  prefs.putUChar("mode", engine.cfg.mode);
  prefs.putBool("melody", engine.cfg.melodyInChord);
  prefs.putBool("bend", engine.cfg.pitchBend);
  prefs.putFloat("gate", engine.cfg.gateDb);
  prefs.putUChar("mch", engine.cfg.melodyChannel);
  prefs.putUChar("cch", engine.cfg.chordChannel);
  prefs.putBool("retrig", engine.cfg.retrigger);
}
static void loadConfig() {
  Config& c = engine.cfg;
  c.key   = prefs.getUChar("key", c.key) % 12;
  c.scale = prefs.getUChar("scale", c.scale);
  if (c.scale >= SCALE_COUNT) c.scale = SCALE_MIN_PENTA;
  c.snap  = prefs.getBool("snap", c.snap);
  c.mode  = (Mode)(prefs.getUChar("mode", c.mode) % MODE_COUNT);
  c.melodyInChord = prefs.getBool("melody", c.melodyInChord);
  c.pitchBend = prefs.getBool("bend", c.pitchBend);
  c.gateDb = prefs.getFloat("gate", c.gateDb);
  c.melodyChannel = prefs.getUChar("mch", c.melodyChannel);
  c.chordChannel  = prefs.getUChar("cch", c.chordChannel);
  c.retrigger     = prefs.getBool("retrig", c.retrigger);
  if (c.melodyChannel < 1 || c.melodyChannel > 16) c.melodyChannel = 1;
  if (c.chordChannel < 1 || c.chordChannel > 16) c.chordChannel = 1;
}

// SysEx über USB: F0 <SYSEX_ID> 4D 32 <cmd> <daten...> F7   (Standard: F0 7D 4D 32 …)
//   01 key scale snap        Tonart 0-11, Skala 0-14 (wie im Akkordlabor), Einrasten 0/1
//   02 mode                  0 Mono, 1 Powerchord, 2 Grundton-Akkord, 3 Akkord erkennen
//   03 gate                  Rauschsperre als positive dB-Zahl, z. B. 50 = -50 dBFS
//   04 melody bend           Melodie im Akkordmodus 0/1, Pitch Bend im Mono-Modus 0/1
//   05 melodyCh chordCh      MIDI-Kanäle 1-16
//   06 retrig                Anstoß-Erkennung 0/1 (neuer Anstoß = neue Note)
//   10                       Einstellungen abfragen
//   7F                       Version abfragen
// Antworten (vom Gerät):
//   10 key scale snap mode melody bend gate melodyCh chordCh retrig   – nach jeder Änderung und auf Anfrage
//   7F major minor patch
static uint8_t sysex[32];
static int sysexLen = 0;

// Kopf F0 <SYSEX_ID> 4D 32 – Länge hängt von der Hersteller-ID ab (1 oder 3 Byte)
constexpr int SYSEX_ID_LEN = sizeof(SYSEX_ID);
constexpr int SYSEX_HDR    = 1 + SYSEX_ID_LEN + 2;   // Index des Befehlsbytes
static_assert(SYSEX_ID_LEN == 1 || (SYSEX_ID_LEN == 3 && SYSEX_ID[0] == 0x00),
              "SYSEX_ID: 1 Byte oder 3 Byte mit 0x00 vorne");

// Kopf in msg schreiben, liefert die Anzahl geschriebener Bytes
static int putHeader(uint8_t* msg) {
  int i = 0;
  msg[i++] = 0xF0;
  for (int k = 0; k < SYSEX_ID_LEN; k++) msg[i++] = SYSEX_ID[k];
  msg[i++] = 0x4D; msg[i++] = 0x32;
  return i;
}

// SysEx über USB senden (in 3-Byte-Pakete zerlegt)
static void usbSendSysex(const uint8_t* m, int n) {
  if (!ENABLE_USB) return;
  int i = 0;
  while (i < n) {
    int left = n - i;
    midiEventPacket_t p = {0, 0, 0, 0};
    if (left > 3) { p.header = 0x4; p.byte1 = m[i]; p.byte2 = m[i + 1]; p.byte3 = m[i + 2]; i += 3; }
    else {
      p.header = (uint8_t)(0x4 + left);   // 0x5/0x6/0x7 = Ende mit 1/2/3 Bytes
      p.byte1 = m[i]; if (left > 1) p.byte2 = m[i + 1]; if (left > 2) p.byte3 = m[i + 2];
      i = n;
    }
    usbMidi.writePacket(&p);
  }
}

static void sendVersion() {
  int maj = 0, min = 0, pat = 0;
  sscanf(FW_VERSION, "%d.%d.%d", &maj, &min, &pat);
  uint8_t msg[16];
  int n = putHeader(msg);
  const uint8_t body[] = {0x7F, (uint8_t)maj, (uint8_t)min, (uint8_t)pat, 0xF7};
  for (uint8_t b : body) msg[n++] = b;
  usbSendSysex(msg, n);
}

static void sendConfig() {
  const Config& c = engine.cfg;
  int gate = (int)lroundf(-c.gateDb);
  if (gate < 0) gate = 0;
  if (gate > 127) gate = 127;
  uint8_t msg[24];
  int n = putHeader(msg);
  const uint8_t body[] = {0x10,
                   c.key, c.scale, (uint8_t)c.snap, (uint8_t)c.mode,
                   (uint8_t)c.melodyInChord, (uint8_t)c.pitchBend, (uint8_t)gate,
                   c.melodyChannel, c.chordChannel, (uint8_t)c.retrigger, 0xF7};
  for (uint8_t b : body) msg[n++] = b;
  usbSendSysex(msg, n);
}

// Nach jeder Änderung: speichern, Akkordlabor informieren
static void configChanged() {
  saveConfig();
  sendConfig();
}

static void handleSysex(const uint8_t* m0, int n0) {
  // Kopf prüfen, danach so weiterarbeiten, als wäre die ID 1 Byte lang
  if (n0 < SYSEX_HDR + 2) return;
  for (int k = 0; k < SYSEX_ID_LEN; k++) if (m0[1 + k] != SYSEX_ID[k]) return;
  if (m0[1 + SYSEX_ID_LEN] != 0x4D || m0[2 + SYSEX_ID_LEN] != 0x32) return;
  const uint8_t* m = m0 + (SYSEX_ID_LEN - 1);   // m[4] = Befehl, m[5..] = Daten
  int n = n0 - (SYSEX_ID_LEN - 1);
  Config& c = engine.cfg;
  uint8_t cmd = m[4];
  if (cmd == 0x7F) { sendVersion(); return; }
  if (cmd == 0x10) { sendConfig(); return; }
  if (cmd == 0x01 && n >= 9) {
    allNotesOff();
    c.key = m[5] % 12;
    if (m[6] < SCALE_COUNT) c.scale = m[6];
    c.snap = m[7] != 0;
  } else if (cmd == 0x02 && n >= 7) {
    setMode((Mode)(m[5] % MODE_COUNT));
  } else if (cmd == 0x03 && n >= 7) {
    c.gateDb = -(float)m[5];
  } else if (cmd == 0x04 && n >= 8) {
    allNotesOff();
    c.melodyInChord = m[5] != 0;
    c.pitchBend = m[6] != 0;
  } else if (cmd == 0x05 && n >= 8) {
    allNotesOff();
    if (m[5] >= 1 && m[5] <= 16) c.melodyChannel = m[5];
    if (m[6] >= 1 && m[6] <= 16) c.chordChannel = m[6];
  } else if (cmd == 0x06 && n >= 7) {
    allNotesOff();
    c.retrigger = m[5] != 0;
  } else return;
  configChanged();
  ledNotice(0, 60, 0, 200);
}

static void pollUsbIn() {
  if (!ENABLE_USB) return;
  midiEventPacket_t p;
  while (usbMidi.readPacket(&p)) {
    uint8_t cin = p.header & 0x0F;
    uint8_t bytes[3] = {p.byte1, p.byte2, p.byte3};
    int count = 0;
    if (cin == 0x4 || cin == 0x7) count = 3;
    else if (cin == 0x6) count = 2;
    else if (cin == 0x5) count = 1;
    else continue;  // keine SysEx-Daten
    for (int i = 0; i < count; ++i) {
      uint8_t b = bytes[i];
      if (b == 0xF0) sysexLen = 0;
      if (sysexLen < (int)sizeof(sysex)) sysex[sysexLen++] = b;
      if (b == 0xF7) { handleSysex(sysex, sysexLen); sysexLen = 0; }
    }
  }
}

// ------------------------------------------------------- Tonart einsingen
static bool keyListening = false;
static int keyCand = -1, keyCandCount = 0, keyFound = -1;

static void keyListenStart() {
  keyListening = true; keyCand = -1; keyCandCount = 0; keyFound = -1;
  engine.muted = true;
  allNotesOff();
}
static void keyListenStep() {
  if (!keyListening) return;
  bool voiced = analyzer.lastHz > 0 && analyzer.lastConfidence > 0.85f && analyzer.lastLevelDb > engine.cfg.gateDb;
  if (!voiced) { keyCandCount = 0; return; }
  int note = (int)lroundf(hzToMidi(analyzer.lastHz));
  if (note == keyCand) ++keyCandCount; else { keyCand = note; keyCandCount = 1; }
  if (keyCandCount == 8) {               // 64 ms stabil -> merken (der letzte stabile Ton gewinnt)
    keyFound = ((keyCand % 12) + 12) % 12;
    ledNotice(0, 60, 0, 120);
  }
}
static void keyListenEnd(bool apply) {
  keyListening = false;
  engine.muted = false;
  if (apply && keyFound >= 0) {
    engine.cfg.key = (uint8_t)keyFound;
    configChanged();
    ledNotice(0, 60, 0, 600);
  } else if (apply) {
    ledNotice(60, 0, 0, 400);            // kein Ton erkannt
  }
}

// ---------------------------------------------------------------- Taste
static bool btnLast = false;
static uint32_t btnDownAt = 0, btnUpAt = 0;
static int holdStage = 0;                // 0 = kurz, 1 = Tonart, 2 = Bluetooth
static bool waitingDouble = false;

static void pollButton() {
  uint32_t now = millis();
  bool down = digitalRead(PIN_BUTTON) == LOW;
  if (down && !btnLast) { btnDownAt = now; holdStage = 0; }
  if (down && holdStage == 0 && now - btnDownAt >= 1000) {
    holdStage = 1; waitingDouble = false;
    keyListenStart();
  }
  if (down && holdStage == 1 && now - btnDownAt >= 4000) holdStage = 2;
  if (!down && btnLast) {
    if (holdStage == 1) keyListenEnd(true);
    else if (holdStage == 2) {
      keyListenEnd(false);
      bleDisconnect();
      bleStartAdvertising();
    } else if (now - btnDownAt > 30) {
      if (waitingDouble && now - btnUpAt < 350) {
        waitingDouble = false;
        allNotesOff();
        engine.cfg.snap = !engine.cfg.snap;
        configChanged();
        if (engine.cfg.snap) ledNotice(0, 60, 0, 400); else ledNotice(50, 40, 0, 400);
      } else {
        waitingDouble = true; btnUpAt = now;
      }
    }
  }
  if (waitingDouble && !down && now - btnUpAt >= 350) {
    waitingDouble = false;
    setMode((Mode)((engine.cfg.mode + 1) % MODE_COUNT));
    configChanged();
  }
  btnLast = down;
}

// ------------------------------------------------------------------- Status
static void updateLed() {
  uint32_t now = millis();
  if (now < noticeUntil) { ledWrite(noticeR, noticeG, noticeB); return; }
  if (holdStage == 2 && btnLast) { ledWrite(0, 40, 40); return; }   // loslassen = Bluetooth
  if (keyListening) { ledWrite(35, 35, 35); return; }               // Tonart einsingen
  if (now < flashUntil)  { ledWrite(50, 50, 50); return; }
  bool advertising = bleAdvertUntil && !bleConnected;
  if (advertising && (now / 250) % 2) { ledWrite(0, 40, 40); return; }
  switch (engine.cfg.mode) {
    case MODE_MONO:  ledWrite(0, 0, 40); break;
    case MODE_POWER: ledWrite(50, 0, 0); break;
    case MODE_DETECT: ledWrite(60, 22, 0); break;
    default:         ledWrite(30, 0, 40); break;
  }
}

static void bleHousekeeping() {
  if (!ENABLE_BLE) return;
  if (bleJustDisconnected) {        // Verbindung weg -> wieder auffindbar machen
    bleJustDisconnected = false;
    bleStartAdvertising();
  }
  if (bleConnected && bleAdvertUntil) bleAdvertUntil = 0;
  if (bleAdvertUntil && (int32_t)(millis() - bleAdvertUntil) > 0) bleStopAdvertising();
}

// ------------------------------------------------------------------- I2S
static void i2sSetup() {
  i2s_chan_config_t chanCfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  chanCfg.dma_frame_num = HOP;
  ESP_ERROR_CHECK(i2s_new_channel(&chanCfg, nullptr, &rxChan));
  i2s_std_config_t stdCfg = {
    .clk_cfg  = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
    .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO),
    .gpio_cfg = {
      .mclk = I2S_GPIO_UNUSED,
      .bclk = (gpio_num_t)PIN_I2S_SCK,
      .ws   = (gpio_num_t)PIN_I2S_WS,
      .dout = I2S_GPIO_UNUSED,
      .din  = (gpio_num_t)PIN_I2S_SD,
      .invert_flags = {false, false, false},
    },
  };
  stdCfg.slot_cfg.slot_mask = I2S_STD_SLOT_LEFT;  // L/R-Pin des INMP441 an GND
  ESP_ERROR_CHECK(i2s_channel_init_std_mode(rxChan, &stdCfg));
  ESP_ERROR_CHECK(i2s_channel_enable(rxChan));
}

// ------------------------------------------------------------------ Setup
void setup() {
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  ledWrite(20, 20, 20);

  prefs.begin("mic2midi", false);
  loadConfig();

  if (ENABLE_USB) {
    usbMidi.begin();
    if (OWN_USB_VID) USB.VID(OWN_USB_VID);
    if (OWN_USB_PID) USB.PID(OWN_USB_PID);
    USB.productName(DEVICE_NAME);
    USB.manufacturerName(MANUFACTURER);
    USB.begin();
  }
  Serial.begin(115200);
  Serial.println("Mic2MIDI " FW_VERSION);
  if (ENABLE_DIN) Serial1.begin(31250, SERIAL_8N1, -1, PIN_MIDI_TX);
  if (ENABLE_BLE) { bleSetup(); bleStartAdvertising(); }

  i2sSetup();
}

// ------------------------------------------------------------------- Loop
void loop() {
  // 128 Samples lesen (blockiert ~8 ms) – gibt den Takt der ganzen Schleife vor
  size_t got = 0;
  if (i2s_channel_read(rxChan, rawBuf, sizeof(rawBuf), &got, 100) == ESP_OK && got == sizeof(rawBuf)) {
    for (int i = 0; i < HOP; ++i) hopBuf[i] = (rawBuf[i] >> 8) / 8388608.0f;  // 24 Bit -> -1..1

    uint32_t t0 = micros();
    bool detect = engine.cfg.mode == MODE_DETECT && !keyListening;
    analyzer.push(hopBuf, detect ? 1000.0f : engine.cfg.gateDb);   // im Erkennungsmodus kein YIN nötig
    keyListenStep();
    if (DEBUG_TIMING) {
      static bool wasLoud = false;
      bool loud = analyzer.lastLevelDb > engine.cfg.gateDb;
      if (loud && !wasLoud && engine.currentNote() < 0) sink.onsetAtMs = millis();
      if (!loud && engine.currentNote() < 0) sink.onsetAtMs = 0;
      wasLoud = loud;
    }
    if (detect) {
      uint8_t pcs[12];
      int nk = scalePcs(engine.cfg, pcs);
      chordDet.minLevelDb = engine.cfg.gateDb;
      if (chordDet.push(hopBuf, HOP, pcs, nk)) chordPlayer.update(chordDet.stable, analyzer.lastLevelDb, engine.cfg);
    }
    engine.process(analyzer.lastHz, analyzer.lastConfidence, analyzer.lastLevelDb);
    if (DEBUG_TIMING) {
      static uint32_t maxUs = 0, lastReport = 0;
      uint32_t us = micros() - t0;
      if (us > maxUs) maxUs = us;
      if (millis() - lastReport >= 500) {     // Budget pro Schritt: 8 ms = Wert 80
        lastReport = millis();
        uint32_t tenths = maxUs / 100;
        sink.cc(16, 102, tenths > 127 ? 127 : tenths);
        maxUs = 0;
      }
    }
    bleFlush();
  }
  pollUsbIn();
  pollButton();
  bleHousekeeping();
  updateLed();
}
