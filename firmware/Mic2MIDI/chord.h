// chord.h – plattformunabhängige Akkorderkennung für Mic2MIDI (Modus „Akkord erkennen“)
//
// Ablauf alle UPDATE_HOPS Analyse-Schritte:
//   1. FFT über die letzten FFT_N Samples (Hann-Fenster)
//   2. Spektrale Spitzen suchen, auf Tonklassen verteilen -> Chroma (12 Werte)
//   3. Mit Akkordvorlagen vergleichen, die Obertöne echter Instrumente enthalten
//   4. Bonus für passenden Basston und für Akkorde der eingestellten Tonart
//   5. Glätten: Ein neuer Akkord gilt erst, wenn er zweimal hintereinander gewinnt.
//      Direkt nach einem Anschlag wird gewartet, bis der neue Klang das Fenster füllt.
//      Ohne neuen Anschlag wechselt derselbe Grundton nicht die Akkordart (beim Ausklingen
//      verschwindet die Terz schneller als Grundton und Quinte, sonst flattert E -> E5 -> E).
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "dsp.h"
#include "music.h"

namespace m2m {

constexpr int CHORD_FFT_N = 4096;        // 256 ms bei 16 kHz, 3,9 Hz pro Bin
constexpr int CHORD_UPDATE_HOPS = 4;     // alle 32 ms neu auswerten
constexpr float CHORD_F_LO = 60.0f, CHORD_F_HI = 2200.0f, CHORD_BASS_HI = 260.0f;

// Akkordarten: Intervalle, Kürzel (wie im Akkordlabor)
struct ChordType { const char* sym; uint8_t n; uint8_t iv[4]; };
// Index 0 = Einzelton: gewinnt bei nur einem Ton (mit Obertönen) und wird nicht ausgegeben
static const ChordType CHORD_TYPES[] = {
  {"(1)",  1, {0}},
  {"5",    2, {0, 7}},
  {"",     3, {0, 4, 7}},
  {"m",    3, {0, 3, 7}},
  {"7",    4, {0, 4, 7, 10}},
  {"maj7", 4, {0, 4, 7, 11}},
  {"m7",   4, {0, 3, 7, 10}},
  {"sus2", 3, {0, 2, 7}},
  {"sus4", 3, {0, 5, 7}},
  {"dim",  3, {0, 3, 6}},
  {"aug",  3, {0, 4, 8}},
};
constexpr int CHORD_TYPE_COUNT = sizeof(CHORD_TYPES) / sizeof(CHORD_TYPES[0]);

struct DetectedChord {
  int8_t root = -1;      // 0..11, -1 = kein Akkord
  int8_t type = 0;       // Index in CHORD_TYPES
  int8_t bass = -1;      // erkannter Basston (Tonklasse)
  float score = 0;
  bool valid() const { return root >= 0 && type != 0; }   // Einzelton zählt nicht als Akkord
  bool same(const DetectedChord& o) const { return root == o.root && type == o.type; }
};

// ------------------------------------------------------------------ FFT
// Iterative Radix-2-FFT (komplex, in-place). Klein und ohne Abhängigkeiten.
inline void fftComplex(float* re, float* im, int n) {
  for (int i = 1, j = 0; i < n; ++i) {               // Bit-Umkehr
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float ang = -2.0f * (float)M_PI / len;
    float wr = cosf(ang), wi = sinf(ang);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; ++k) {
        int a = i + k, b = a + len / 2;
        float xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr;        im[a] += xi;
        float t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
      }
    }
  }
}

// ------------------------------------------------------------ Erkennung
class ChordDetector {
 public:
  float minScore = 0.80f;     // darunter: kein Akkord
  float bassBonus = 0.06f;    // Grundton = tiefster deutlicher Ton
  float keyBonus = 0.02f;     // Akkord gehört zur eingestellten Tonart
  float seventhPenalty = 0.025f;  // Dreiklang bevorzugen, wenn der Vierklang nicht klar ist
  float powerPenalty = 0.015f;    // Powerchord nur, wenn die Terz wirklich fehlt
                                  // (der 5. Oberton des Grundtons ist die große Terz)
  float minLevelDb = -55.0f;      // Rauschsperre: leiser = kein Akkord (Firmware setzt die Geräte-Rauschsperre)
  int confirmUpdates = 2;     // so oft hintereinander muss ein neuer Akkord gewinnen
  float settleRatio = 1.5f;   // jüngstes Viertel lauter als 1,5 x Fensterschnitt: Fenster noch nicht aussagekräftig
  float onsetRatio = 1.8f;    // Pegelsprung (Effektivwert) zwischen zwei 32-ms-Blöcken = neuer Anschlag
  int onsetHoldUpdates = 10;  // so lange nach einem Anschlag darf sich die Akkordart ändern (~320 ms)
  float switchMargin = 0.03f; // neuer Akkord muss so viel besser passen als der klingende

  ChordDetector() { buildTemplates(); for (int i = 0; i < CHORD_FFT_N; ++i) window_[i] = 0.5f - 0.5f * cosf(2 * (float)M_PI * i / (CHORD_FFT_N - 1)); }

  // Pro Analyse-Schritt die neuen Samples hineinschieben. Liefert true, wenn neu ausgewertet wurde.
  bool push(const float* hop, int n, const uint8_t* keyPcs = nullptr, int keyCount = 0) {
    memmove(buf_, buf_ + n, (CHORD_FFT_N - n) * sizeof(float));
    memcpy(buf_ + CHORD_FFT_N - n, hop, n * sizeof(float));
    if (++hopCount_ < CHORD_UPDATE_HOPS) return false;
    hopCount_ = 0;
    // Pegel: jüngster 32-ms-Block, der davor, jüngstes Viertel, ganzes Fenster
    const int blk = HOP * CHORD_UPDATE_HOPS, q = CHORD_FFT_N / 4;
    float eNow = energy(CHORD_FFT_N - blk, blk), ePrev = energy(CHORD_FFT_N - 2 * blk, blk);
    float eQuarter = energy(CHORD_FFT_N - q, q), eAll = energy(0, CHORD_FFT_N);
    if (eNow > ePrev * onsetRatio * onsetRatio && eNow > 1e-10f) onsetTimer_ = onsetHoldUpdates;
    else if (onsetTimer_ > 0) --onsetTimer_;
    DetectedChord now = analyze(keyPcs, keyCount);
    if (10.0f * log10f(eQuarter + 1e-20f) < minLevelDb) now = DetectedChord();   // zu leise
    raw = now;
    settling = eQuarter > eAll * settleRatio * settleRatio;
    if (settling) return true;                      // abwarten, Fenster enthält noch zu viel „davor“

    // Gleicher Grundton, andere Art ohne neuen Anschlag: beim Alten bleiben
    if (now.valid() && stable.valid() && now.root == stable.root && !now.same(stable) && onsetTimer_ == 0) now = stable;
    // Anderer Grundton muss deutlich besser passen als der klingende Akkord
    if (now.valid() && stable.valid() && now.root != stable.root && now.score < scoreOf(stable) + switchMargin) now = stable;

    if (now.valid() && now.same(candidate_)) ++candCount_;
    else { candidate_ = now; candCount_ = now.valid() ? 1 : 0; }
    if (now.valid() && candCount_ >= confirmUpdates && !now.same(stable)) stable = now;
    if (!now.valid()) { if (++invalidCount_ >= 2) stable = DetectedChord(); } else invalidCount_ = 0;
    return true;
  }

  void reset() { memset(buf_, 0, sizeof(buf_)); stable = raw = candidate_ = DetectedChord(); candCount_ = invalidCount_ = hopCount_ = onsetTimer_ = 0; settling = false; }

  bool settling = false;     // true: Fenster füllt sich noch nach einem Anschlag
  DetectedChord stable;      // geglättetes Ergebnis (das wird gespielt)
  DetectedChord raw;         // letzte Einzelauswertung
  float chroma[12] = {0};

 private:
  float energy(int from, int n) const {
    double s = 0;
    for (int i = from; i < from + n; ++i) s += (double)buf_[i] * buf_[i];
    return (float)(s / n);
  }

  // Passung eines bestimmten Akkords auf das aktuelle Chroma (gleiche Regeln wie analyze)
  float scoreOf(const DetectedChord& c) const {
    float s = 0;
    for (int i = 0; i < 12; ++i) s += chroma[i] * tmpl_[c.type][(i - c.root + 12) % 12];
    if (lastBass_ == c.root) s += bassBonus;
    if (CHORD_TYPES[c.type].n == 4) s -= seventhPenalty;
    if (CHORD_TYPES[c.type].n == 2) s -= powerPenalty;
    if (lastKeyCount_ > 0 && inKey(c.root, c.type, lastKeyPcs_, lastKeyCount_)) s += keyBonus;
    return s;
  }

  DetectedChord analyze(const uint8_t* keyPcs, int keyCount) {
    lastKeyCount_ = keyCount > 12 ? 12 : keyCount;
    for (int i = 0; i < lastKeyCount_; ++i) lastKeyPcs_[i] = keyPcs[i];
    for (int i = 0; i < CHORD_FFT_N; ++i) { re_[i] = buf_[i] * window_[i]; im_[i] = 0; }
    fftComplex(re_, im_, CHORD_FFT_N);
    const int half = CHORD_FFT_N / 2;
    const float binHz = (float)SAMPLE_RATE / CHORD_FFT_N;
    int k0 = (int)(CHORD_F_LO / binHz), k1 = (int)(CHORD_F_HI / binHz);
    float maxMag = 0;
    for (int k = k0; k <= k1; ++k) { mag_[k] = sqrtf(re_[k] * re_[k] + im_[k] * im_[k]); if (mag_[k] > maxMag) maxMag = mag_[k]; }
    (void)half;
    memset(chroma, 0, sizeof(chroma));
    DetectedChord out;
    if (maxMag < 1e-6f) return out;
    float floorMag = maxMag * 0.04f;               // Spitzen unter -28 dB ignorieren
    int bassPc = -1;
    for (int k = k0 + 1; k < k1; ++k) {
      float m = mag_[k];
      if (m < floorMag || m < mag_[k - 1] || m < mag_[k + 1]) continue;
      // parabolische Interpolation auf log-Betrag
      float a = logf(mag_[k - 1] + 1e-12f), b = logf(m + 1e-12f), c = logf(mag_[k + 1] + 1e-12f);
      float den = a - 2 * b + c, off = fabsf(den) > 1e-9f ? 0.5f * (a - c) / den : 0;
      float f = (k + off) * binHz;
      float midi = 69.0f + 12.0f * log2f(f / 440.0f);
      int nearest = (int)lroundf(midi);
      float dev = fabsf(midi - nearest);              // 0 .. 0,5 Halbton
      float w = m * cosf((float)M_PI * dev) * cosf((float)M_PI * dev);
      int pc = ((nearest % 12) + 12) % 12;
      chroma[pc] += w;
      // Basston = tiefste deutliche Spitze (mind. 25 % der stärksten)
      if (bassPc < 0 && f < CHORD_BASS_HI && m >= maxMag * 0.25f) bassPc = pc;
    }
    // Kompression: laute Töne nicht übermächtig werden lassen, dann normieren
    float norm = 0;
    for (int i = 0; i < 12; ++i) { chroma[i] = sqrtf(chroma[i]); norm += chroma[i] * chroma[i]; }
    norm = sqrtf(norm);
    if (norm < 1e-9f) return out;
    for (int i = 0; i < 12; ++i) chroma[i] /= norm;

    float best = -1;
    for (int t = 0; t < CHORD_TYPE_COUNT; ++t) {
      for (int r = 0; r < 12; ++r) {
        float s = 0;
        for (int i = 0; i < 12; ++i) s += chroma[i] * tmpl_[t][(i - r + 12) % 12];
        if (bassPc == r) s += bassBonus;
        if (CHORD_TYPES[t].n == 4) s -= seventhPenalty;
        if (CHORD_TYPES[t].n == 2) s -= powerPenalty;
        if (keyCount > 0 && inKey(r, t, keyPcs, keyCount)) s += keyBonus;
        if (s > best) { best = s; out.root = (int8_t)r; out.type = (int8_t)t; }
      }
    }
    out.score = best; out.bass = (int8_t)bassPc; lastBass_ = bassPc;
    if (best < minScore) out.root = -1;
    return out;   // type 0 (Einzelton) liefert valid() == false
  }

  static bool inKey(int root, int type, const uint8_t* keyPcs, int keyCount) {
    const ChordType& ct = CHORD_TYPES[type];
    for (int j = 0; j < ct.n; ++j) {
      int pc = (root + ct.iv[j]) % 12; bool found = false;
      for (int k = 0; k < keyCount; ++k) if (keyPcs[k] == pc) found = true;
      if (!found) return false;
    }
    return true;
  }

  // Vorlagen mit Obertönen: jeder Akkordton bringt seine Harmonischen mit (abnehmend)
  void buildTemplates() {
    for (int t = 0; t < CHORD_TYPE_COUNT; ++t) {
      float v[12] = {0};
      for (int j = 0; j < CHORD_TYPES[t].n; ++j) {
        for (int h = 1; h <= 6; ++h) {
          int pc = (CHORD_TYPES[t].iv[j] + (int)lroundf(12.0f * log2f((float)h))) % 12;
          v[pc] += powf(0.62f, (float)(h - 1));
        }
      }
      float norm = 0;
      for (int i = 0; i < 12; ++i) { v[i] = sqrtf(v[i]); norm += v[i] * v[i]; }
      norm = sqrtf(norm);
      for (int i = 0; i < 12; ++i) tmpl_[t][i] = v[i] / norm;
    }
  }

  float buf_[CHORD_FFT_N] = {0};
  float window_[CHORD_FFT_N];
  float re_[CHORD_FFT_N], im_[CHORD_FFT_N], mag_[CHORD_FFT_N / 2 + 1];
  float tmpl_[CHORD_TYPE_COUNT][12];
  DetectedChord candidate_;
  int candCount_ = 0, invalidCount_ = 0, hopCount_ = 0, onsetTimer_ = 0;
  int lastBass_ = -1, lastKeyCount_ = 0;
  uint8_t lastKeyPcs_[12] = {0};
};

// ------------------------------------------------------------ Ausgabe
// Spielt den erkannten Akkord in Gitarrenlage: Bass E2..D#3, Akkordtöne E3..D#4.
// Gemeinsame Töne klingen beim Wechsel weiter.
class ChordPlayer {
 public:
  explicit ChordPlayer(MidiSink& sink) : out_(sink) {}

  void update(const DetectedChord& c, float levelDb, const Config& cfg) {
    if (!c.valid()) { allOff(); current_ = DetectedChord(); return; }
    if (c.same(current_) && channel_ == cfg.chordChannel) return;
    current_ = c;
    uint8_t notes[5]; int n = 0;
    notes[n++] = (uint8_t)(40 + ((c.root - 4) % 12 + 12) % 12);
    const ChordType& t = CHORD_TYPES[c.type];
    for (int j = 0; j < t.n; ++j) {
      uint8_t note = (uint8_t)(52 + ((c.root + t.iv[j] - 4) % 12 + 12) % 12);
      bool dup = false;
      for (int k = 0; k < n; ++k) if (notes[k] == note) dup = true;
      if (!dup && n < 5) notes[n++] = note;
    }
    float v = (levelDb - cfg.gateDb) / 35.0f;
    if (v < 0) v = 0;
    if (v > 1) v = 1;
    uint8_t vel = (uint8_t)(40 + v * 87);
    if (channel_ != cfg.chordChannel) allOff();
    channel_ = cfg.chordChannel;
    for (int i = 0; i < held_; ++i) {
      bool keep = false;
      for (int k = 0; k < n; ++k) if (notes[k] == heldNotes_[i]) keep = true;
      if (!keep) out_.noteOff(channel_, heldNotes_[i]);
    }
    for (int k = 0; k < n; ++k) {
      bool was = false;
      for (int i = 0; i < held_; ++i) if (heldNotes_[i] == notes[k]) was = true;
      if (!was) out_.noteOn(channel_, notes[k], vel);
    }
    memcpy(heldNotes_, notes, n); held_ = n;
  }

  void allOff() {
    for (int i = 0; i < held_; ++i) out_.noteOff(channel_, heldNotes_[i]);
    held_ = 0; current_ = DetectedChord();
  }
  const DetectedChord& current() const { return current_; }

 private:
  MidiSink& out_;
  DetectedChord current_;
  uint8_t heldNotes_[5]; int held_ = 0; uint8_t channel_ = 1;
};

}  // namespace m2m
