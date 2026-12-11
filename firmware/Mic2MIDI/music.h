// music.h – plattformunabhängige Musiklogik für Mic2MIDI:
// Skalen, Einrasten auf die Skala, Notenverfolgung, Powerchords, Grundton-Akkorde.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace m2m {

// Reihenfolge = Reihenfolge im Akkordlabor (Modus-Auswahl). Index wird per SysEx übertragen.
struct Scale { const char* name; uint8_t n; uint8_t iv[8]; };
static const Scale SCALES[] = {
  {"Ionisch",        7, {0,2,4,5,7,9,11}},
  {"Dorisch",        7, {0,2,3,5,7,9,10}},
  {"Phrygisch",      7, {0,1,3,5,7,8,10}},
  {"Lydisch",        7, {0,2,4,6,7,9,11}},
  {"Mixolydisch",    7, {0,2,4,5,7,9,10}},
  {"Aeolisch",       7, {0,2,3,5,7,8,10}},
  {"Lokrisch",       7, {0,1,3,5,6,8,10}},
  {"Harm. Moll",     7, {0,2,3,5,7,8,11}},
  {"Mel. Moll",      7, {0,2,3,5,7,9,11}},
  {"Dur-Penta",      5, {0,2,4,7,9}},
  {"Moll-Penta",     5, {0,3,5,7,10}},
  {"Blues",          6, {0,3,5,6,7,10}},
  {"Ganzton",        6, {0,2,4,6,8,10}},
  {"Verm. H-G",      8, {0,1,3,4,6,7,9,10}},
  {"Verm. G-H",      8, {0,2,3,5,6,8,9,11}},
};
constexpr int SCALE_COUNT = sizeof(SCALES) / sizeof(SCALES[0]);
constexpr int SCALE_IONIAN = 0, SCALE_AEOLIAN = 5, SCALE_MAJ_PENTA = 9, SCALE_MIN_PENTA = 10, SCALE_BLUES = 11;

enum Mode : uint8_t { MODE_MONO = 0, MODE_POWER = 1, MODE_CHORD = 2, MODE_DETECT = 3, MODE_COUNT = 4 };
// MODE_DETECT: hineingespielte Akkorde erkennen (chord.h), die Engine bleibt dann stumm

struct Config {
  uint8_t key = 4;                  // 0 = C ... 4 = E
  uint8_t scale = SCALE_MIN_PENTA;  // E-Moll-Pentatonik: Rock-Standard
  bool    snap = false;             // gesungene Töne auf die Skala einrasten
  Mode    mode = MODE_MONO;
  bool    melodyInChord = false;    // im Akkordmodus zusätzlich die Melodie senden
  bool    pitchBend = false;        // Mono: Feinstimmung per Pitch Bend (±2 HT)
  bool    retrigger = true;         // neuer Anstoß (Zunge, Silbe) = neue Note, auch bei gleicher Tonhöhe
  float   gateDb = -50.0f;          // Rauschsperre in dBFS
  uint8_t melodyChannel = 1;        // 1..16
  uint8_t chordChannel = 1;         // 1..16
};

// Tonklassen der eingestellten Tonart (für den Tonart-Bonus der Akkorderkennung)
inline int scalePcs(const Config& c, uint8_t* out) {
  const auto& s = SCALES[c.scale];
  for (int i = 0; i < s.n; ++i) out[i] = (uint8_t)((c.key + s.iv[i]) % 12);
  return s.n;
}

inline bool inScale(int pc, const Config& c) {
  const Scale& s = SCALES[c.scale];
  int rel = ((pc - c.key) % 12 + 12) % 12;
  for (int i = 0; i < s.n; ++i) if (s.iv[i] == rel) return true;
  return false;
}

// Nächstgelegene Skalennote zu einer (gebrochenen) MIDI-Tonhöhe.
inline int snapToScale(float midi, const Config& c) {
  int base = (int)lroundf(midi);
  int best = base; float bestDist = 1e9f;
  for (int d = -6; d <= 6; ++d) {
    int n = base + d;
    if (!inScale(n % 12, c)) continue;
    float dist = fabsf(midi - n);
    if (dist < bestDist) { bestDist = dist; best = n; }
  }
  return best;
}

// ---------------------------------------------------------------- Harmonizer
struct Chord { int8_t root = -1; uint8_t iv[3] = {0, 0, 0}; bool valid() const { return root >= 0; } };

inline bool chordHasPc(const Chord& ch, int pc) {
  if (!ch.valid()) return false;
  for (int i = 0; i < 3; ++i) if ((ch.root + ch.iv[i]) % 12 == pc) return true;
  return false;
}

// Pentatonik/Blues haben keine Terzschichtung -> Akkorde aus der Elternskala nehmen.
inline int parentScale(int scale) {
  if (scale == SCALE_MAJ_PENTA) return SCALE_IONIAN;
  if (scale == SCALE_MIN_PENTA || scale == SCALE_BLUES) return SCALE_AEOLIAN;
  return scale;
}

inline Chord degreeTriad(const Scale& s, int key, int deg) {
  Chord ch;
  int base = s.iv[deg];
  ch.root = (int8_t)((key + base) % 12);
  for (int k = 0; k < 3; ++k) {
    int idx = deg + 2 * k;
    int v = s.iv[idx % s.n] + 12 * (idx / s.n) - base;
    ch.iv[k] = (uint8_t)(v % 12);
  }
  return ch;
}

inline bool isDiminished(const Chord& c) { return c.iv[1] == 3 && c.iv[2] == 6; }

// Grundton-Modus: der gesungene Ton ist der Grundton, die Tonart bestimmt
// Dur/Moll/vermindert. Töne außerhalb der Skala werden zum Powerchord.
inline Chord rootChord(int pc, const Config& c) {
  const Scale& s = SCALES[parentScale(c.scale)];
  for (int deg = 0; deg < s.n; ++deg) {
    if ((c.key + s.iv[deg]) % 12 == pc) return degreeTriad(s, c.key, deg);
  }
  Chord power; power.root = (int8_t)pc; power.iv[0] = 0; power.iv[1] = 7; power.iv[2] = 7;
  return power;
}

// Gitarrenlage: Bass E2..D#3 (40..51), Akkordtöne E3..D#4 (52..63)
inline int voiceChord(const Chord& ch, uint8_t* out) {
  int n = 0;
  out[n++] = (uint8_t)(40 + ((ch.root - 4) % 12 + 12) % 12);
  for (int i = 0; i < 3; ++i) {
    uint8_t note = (uint8_t)(52 + (((ch.root + ch.iv[i]) - 4) % 12 + 12) % 12);
    bool dup = false;
    for (int k = 0; k < n; ++k) if (out[k] == note) dup = true;
    if (!dup) out[n++] = note;
  }
  return n;
}

inline int voicePower(int pc, uint8_t* out) {
  uint8_t r = (uint8_t)(40 + ((pc - 4) % 12 + 12) % 12);  // tiefe E-Saite aufwärts
  out[0] = r; out[1] = (uint8_t)(r + 7); out[2] = (uint8_t)(r + 12);
  return 3;
}

// ------------------------------------------------------------------- Engine
// Bekommt pro Analyse-Schritt (8 ms) Tonhöhe + Pegel und erzeugt MIDI-Ereignisse.
class MidiSink {
 public:
  virtual void noteOn(uint8_t ch, uint8_t note, uint8_t vel) = 0;
  virtual void noteOff(uint8_t ch, uint8_t note) = 0;
  virtual void pitchBend(uint8_t ch, int value) = 0;  // -8192..8191
  virtual ~MidiSink() {}
};

class Engine {
 public:
  Config cfg;
  bool muted = false;     // z. B. während die Tonart eingesungen wird
  // Zeitkonstanten in Analyse-Schritten à 8 ms
  int onsetHops = 2;      // erster Ton nach 16 ms Stabilität
  int changeHops = 3;     // Tonwechsel nach 24 ms Stabilität
  int releaseHops = 8;    // Note-Off nach 64 ms Stille
  float minConfidence = 0.8f;
  // Anstoß-Erkennung: kurze Lücke ODER Pegel-Einbruch mit Wiederanstieg
  int   gapHops = 2;      // Lücke ab 16 ms zählt als neuer Anstoß
  float dipDb = 9.0f;     // so weit muss der Pegel unter den letzten Spitzenwert fallen …
  float riseDb = 6.0f;    // … und danach wieder steigen
  int   dipMaxHops = 12;  // Einbruch muss innerhalb ~100 ms zurückkommen (sonst Ausklingen)
  int   retrigSameHops = 7; // gleiche Tonhöhe nach Anstoß erst nach 56 ms neu anschlagen:
                            // die Finger kommen oft kurz nach der Zunge (sonst Geisternote)
  int   refractoryHops = 8; // nach jedem Notenstart 64 ms lang keinen neuen Anstoß werten
                            // (sonst zählt ein Anstoß mit Tonwechsel doppelt)

  explicit Engine(MidiSink& sink) : out_(sink) {}

  // hz = 0 bedeutet: kein Ton erkannt
  void process(float hz, float confidence, float levelDb) {
    if (cfg.mode == MODE_DETECT) { if (melody_ >= 0) allOff(); return; }
    bool voiced = !muted && hz > 0 && confidence >= minConfidence && levelDb > cfg.gateDb;
    trackDip(levelDb);
    if (!voiced) {
      candCount_ = 0;
      if (melody_ >= 0 && (muted || ++silent_ >= releaseHops)) allOff();
      return;
    }
    // Ton kommt nach kurzer Lücke zurück, Note klingt noch -> Anstoß
    if (cfg.retrigger && melody_ >= 0 && silent_ >= gapHops) markOnset();
    silent_ = 0;
    float midi = hzToMidiLocal(hz);
    int cand = cfg.snap ? snapToScale(midi, cfg) : (int)lroundf(midi);
    // Hysterese: in der Nähe der aktuellen Note bleiben
    if (melody_ >= 0 && cand != melody_ && fabsf(midi - melody_) < 0.7f) cand = melody_;

    if (cand == candNote_) ++candCount_; else { candNote_ = cand; candCount_ = 1; }

    int needed = melody_ < 0 ? onsetHops : changeHops;
    if (retrigPending_ && candCount_ >= (cand == melody_ ? retrigSameHops : onsetHops)) {
      retrigPending_ = false;
      retriggerNote(cand, velocityFromDb(levelDb));
    } else if (cand != melody_ && candCount_ >= needed) {
      retrigPending_ = false;
      startNote(cand, velocityFromDb(levelDb));
    }
    if (melody_ >= 0 && cfg.mode == MODE_MONO && cfg.pitchBend) sendBend(midi - melody_);
  }

  void allOff() {
    for (int i = 0; i < heldCount_; ++i) out_.noteOff(heldCh_[i], held_[i]);
    heldCount_ = 0;
    if (lastBend_ != 0) { out_.pitchBend(cfg.melodyChannel, 0); lastBend_ = 0; }
    melody_ = -1; candNote_ = -1; candCount_ = 0; silent_ = 0;
    retrigPending_ = false; dipArmed_ = false; peakDb_ = -180;
  }

  void setMode(Mode m) { allOff(); cfg.mode = m; }
  int currentNote() const { return melody_; }

 private:
  static float hzToMidiLocal(float hz) { return 69.0f + 12.0f * log2f(hz / 440.0f); }

  void markOnset() {
    if (sinceStart_ < refractoryHops) { dipArmed_ = false; return; }
    retrigPending_ = true;
    candCount_ = 0;          // nach dem Anstoß die Tonhöhe kurz neu bestätigen
    dipArmed_ = false;
  }

  // Pegelverlauf: Spitzenwert folgt nach oben sofort, fällt langsam (0,5 dB pro Schritt).
  // Fällt der Pegel deutlich darunter und steigt kurz danach wieder, war das ein Anstoß.
  void trackDip(float levelDb) {
    if (sinceStart_ < 1000) ++sinceStart_;
    if (!cfg.retrigger || melody_ < 0 || muted) { peakDb_ = levelDb; dipArmed_ = false; return; }
    if (levelDb > peakDb_) peakDb_ = levelDb; else peakDb_ -= 0.5f;
    if (!dipArmed_) {
      if (levelDb < peakDb_ - dipDb) { dipArmed_ = true; dipMinDb_ = levelDb; dipHops_ = 0; }
      return;
    }
    if (levelDb < dipMinDb_) dipMinDb_ = levelDb;
    if (levelDb > dipMinDb_ + riseDb && levelDb > cfg.gateDb) {
      peakDb_ = levelDb;
      markOnset();
    } else if (++dipHops_ > dipMaxHops) {
      dipArmed_ = false;     // kam nicht zurück: normales Ausklingen
    }
  }

  // Neu anschlagen: alle klingenden Töne aus, dann neu an (auch gemeinsame Töne)
  void retriggerNote(int note, uint8_t vel) {
    for (int i = 0; i < heldCount_; ++i) out_.noteOff(heldCh_[i], held_[i]);
    heldCount_ = 0;
    startNote(note, vel);
  }

  uint8_t velocityFromDb(float db) const {
    float t = (db - cfg.gateDb) / 35.0f;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return (uint8_t)(40 + t * 87);
  }

  void startNote(int note, uint8_t vel) {
    melody_ = note; vel_ = vel;
    sinceStart_ = 0; dipArmed_ = false; retrigPending_ = false;
    if (lastBend_ != 0) { out_.pitchBend(cfg.melodyChannel, 0); lastBend_ = 0; }
    uint8_t notes[5]; uint8_t chans[5]; int n = 0;
    if (cfg.mode == MODE_MONO) {
      notes[n] = (uint8_t)note; chans[n++] = cfg.melodyChannel;
    } else {
      n = cfg.mode == MODE_POWER ? voicePower(note % 12, notes)
                                 : voiceChord(rootChord(note % 12, cfg), notes);
      for (int i = 0; i < n; ++i) chans[i] = cfg.chordChannel;
      if (cfg.mode == MODE_CHORD && cfg.melodyInChord) { notes[n] = (uint8_t)note; chans[n++] = cfg.melodyChannel; }
    }
    setHeld(notes, chans, n);
  }

  // Nur Unterschiede senden: gemeinsame Töne klingen weiter.
  void setHeld(const uint8_t* notes, const uint8_t* chans, int n) {
    for (int i = 0; i < heldCount_; ++i) {
      bool keep = false;
      for (int k = 0; k < n; ++k) if (notes[k] == held_[i] && chans[k] == heldCh_[i]) keep = true;
      if (!keep) out_.noteOff(heldCh_[i], held_[i]);
    }
    for (int k = 0; k < n; ++k) {
      bool was = false;
      for (int i = 0; i < heldCount_; ++i) if (notes[k] == held_[i] && chans[k] == heldCh_[i]) was = true;
      if (!was) out_.noteOn(chans[k], notes[k], vel_);
    }
    memcpy(held_, notes, n); memcpy(heldCh_, chans, n); heldCount_ = n;
  }

  void sendBend(float semis) {
    int v = (int)lroundf(semis / 2.0f * 8192.0f);
    if (v < -8192) v = -8192;
    if (v > 8191) v = 8191;
    if (abs(v - lastBend_) >= 64) { out_.pitchBend(cfg.melodyChannel, v); lastBend_ = v; }
  }

  MidiSink& out_;
  int melody_ = -1, candNote_ = -1, candCount_ = 0, silent_ = 0, lastBend_ = 0;
  uint8_t vel_ = 100;
  uint8_t held_[5], heldCh_[5]; int heldCount_ = 0;
  bool retrigPending_ = false, dipArmed_ = false;
  float peakDb_ = -180, dipMinDb_ = 0;
  int dipHops_ = 0, sinceStart_ = 1000;
};

}  // namespace m2m
