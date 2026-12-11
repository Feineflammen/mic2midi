// dsp.h – plattformunabhängige Signalverarbeitung für Mic2MIDI
// Tonhöhenerkennung nach YIN (de Cheveigné & Kawahara, 2002), mehrstufig:
// hohe Töne werden mit kurzem Fenster erkannt, nur tiefe brauchen das lange.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace m2m {

constexpr int   SAMPLE_RATE = 16000;
constexpr int   HOP         = 128;                     // 8 ms pro Analyse-Schritt
constexpr int   WIN         = 1024;                    // Analysepuffer (64 ms)
constexpr float F_MIN       = 70.0f;                   // ~C#2, tiefe Männerstimme
constexpr float F_MAX       = 2500.0f;                 // ~D#7, deckt Pfeifen und Sopran ab
constexpr int   TAU_MIN     = (int)(SAMPLE_RATE / F_MAX);
constexpr int   TAU_MAX     = (int)(SAMPLE_RATE / F_MIN);

// Stufen: Integrationsfenster W und größte Periode tauMax (= tiefste Frequenz).
// Es wird immer das NEUESTE Stück Signal analysiert.
struct YinStage { int w; int tauMax; };
constexpr YinStage YIN_STAGES[] = {
  {128,  64},       // ab 250 Hz, braucht nur 12 ms Signal
  {256, 128},       // ab 125 Hz, 24 ms
  {512, TAU_MAX},   // ab  70 Hz, 46 ms
};
constexpr int YIN_STAGE_COUNT = sizeof(YIN_STAGES) / sizeof(YIN_STAGES[0]);
static_assert(512 + TAU_MAX + 2 <= WIN, "Analysefenster zu klein");

// Einpoliger Hochpass gegen Gleichanteil und Trittschall.
struct DcBlocker {
  float x1 = 0, y1 = 0, r = 0.995f;
  inline float process(float x) { float y = x - x1 + r * y1; x1 = x; y1 = y; return y; }
};

inline float rmsDb(const float* x, int n) {
  double s = 0;
  for (int i = 0; i < n; ++i) s += (double)x[i] * x[i];
  float rms = sqrtf((float)(s / n));
  return rms > 1e-9f ? 20.0f * log10f(rms) : -180.0f;
}

inline float hzToMidi(float hz) { return 69.0f + 12.0f * log2f(hz / 440.0f); }

class Yin {
 public:
  float threshold = 0.15f;     // kleiner = strenger
  float maxAperiodic = 0.35f;  // darüber gilt das Signal als ungestimmt
  float acceptEarly = 0.90f;   // Mindest-Konfidenz, damit eine kurze Stufe genügt

  // end zeigt hinter das neueste Sample. Rückgabe: Hz oder 0; confidence 0..1.
  float detect(const float* end, float& confidence) {
    for (int s = 0; s < YIN_STAGE_COUNT; ++s) {
      const YinStage& st = YIN_STAGES[s];
      bool last = s == YIN_STAGE_COUNT - 1;
      int tau = 0;
      float hz = detectStage(end, st.w, st.tauMax, confidence, tau);
      // Kurze Stufe nur akzeptieren, wenn eindeutig und nicht am Rand des Suchbereichs
      if (last) return hz;
      if (hz > 0 && confidence >= acceptEarly && tau < st.tauMax * 3 / 4) return hz;
    }
    return 0;
  }

  float detectStage(const float* end, int w, int tauMax, float& confidence, int& tauOut) {
    confidence = 0; tauOut = 0;
    const float* x = end - (w + tauMax + 2);
    // 1) Differenzfunktion
    for (int tau = 1; tau <= tauMax + 1; ++tau) {
      float s = 0;
      const float* a = x;
      const float* b = x + tau;
      for (int j = 0; j < w; ++j) { float d = a[j] - b[j]; s += d * d; }
      d_[tau] = s;
    }
    // 2) kumulativ normierte Differenz
    d_[0] = 1.0f;
    float running = 0;
    for (int tau = 1; tau <= tauMax + 1; ++tau) {
      running += d_[tau];
      d_[tau] = running > 0 ? d_[tau] * tau / running : 1.0f;
    }
    // 3) erstes Minimum unter der Schwelle
    int tau = -1;
    for (int t = TAU_MIN; t <= tauMax; ++t) {
      if (d_[t] < threshold) {
        while (t + 1 <= tauMax && d_[t + 1] < d_[t]) ++t;
        tau = t;
        break;
      }
    }
    if (tau < 0) {  // kein klarer Treffer -> globales Minimum, wenn gut genug
      float best = 2.0f;
      for (int t = TAU_MIN; t <= tauMax; ++t) if (d_[t] < best) { best = d_[t]; tau = t; }
      if (tau < 0 || best > maxAperiodic) return 0;
    }
    // 4) parabolische Interpolation
    float better = (float)tau;
    if (tau > 1 && tau < tauMax + 1) {
      float s0 = d_[tau - 1], s1 = d_[tau], s2 = d_[tau + 1];
      float den = 2.0f * (2.0f * s1 - s2 - s0);
      if (fabsf(den) > 1e-12f) better = tau + (s2 - s0) / den;
    }
    confidence = 1.0f - d_[tau];
    if (confidence < 0) confidence = 0;
    tauOut = tau;
    return (float)SAMPLE_RATE / better;
  }

 private:
  float d_[TAU_MAX + 2];
};

// Komplette Analysekette pro Schritt: gemeinsam für Firmware und PC-Tests.
class Analyzer {
 public:
  Yin yin;
  float lastLevelDb = -180, lastHz = 0, lastConfidence = 0;

  // hop: HOP Samples im Bereich -1..1. gateDb: unterhalb wird nicht gerechnet.
  void push(const float* hop, float gateDb) {
    memmove(win_, win_ + HOP, (WIN - HOP) * sizeof(float));
    float* dst = win_ + WIN - HOP;
    for (int i = 0; i < HOP; ++i) dst[i] = dc_.process(hop[i]);
    lastLevelDb = rmsDb(dst, HOP);
    lastHz = 0; lastConfidence = 0;
    if (lastLevelDb > gateDb) lastHz = yin.detect(win_ + WIN, lastConfidence);
  }

 private:
  float win_[WIN] = {0};
  DcBlocker dc_;
};

}  // namespace m2m
