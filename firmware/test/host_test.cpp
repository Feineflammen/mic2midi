// Host-Test für Mic2MIDI: aus dem Ordner firmware/ mit  ./test/run_tests.sh  starten
// Prüft Tonhöhe, Latenz, Robustheit und Musiklogik mit künstlichen Signalen.
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <string>
#include "../Mic2MIDI/dsp.h"
#include "../Mic2MIDI/music.h"
using namespace m2m;

static const char* NN[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","H"};
std::string nn(int m) { return std::string(NN[m % 12]) + std::to_string(m / 12 - 1); }

int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("  FAIL: %s\n", msg); fails++; } } while (0)

// Stimmähnliches Signal. formant=true: Obertöne 4–8 stark (Vokal „a“ einer Männerstimme)
struct Voice {
  double ph = 0; unsigned seed = 1; bool formant = false; double vibrato = 0.004;
  float next(float hz) {
    double f = hz * (1 + vibrato * sin(2 * M_PI * 5.5 * t_));
    t_ += 1.0 / SAMPLE_RATE;
    ph += 2 * M_PI * f / SAMPLE_RATE;
    static const double normal[]  = {1.0, 0.6, 0.45, 0.3, 0.15, 0.1, 0.05, 0.03};
    static const double vowelA[]  = {0.3, 0.5, 0.7, 1.0, 1.0, 0.9, 0.7, 0.5};
    const double* a = formant ? vowelA : normal;
    double s = 0;
    for (int k = 1; k <= 8; ++k) if (k * f < SAMPLE_RATE / 2.0) s += a[k - 1] * sin(k * ph);  // bandbegrenzt wie im INMP441
    seed = seed * 1103515245 + 12345;
    double noise = ((seed >> 16) & 0x7fff) / 32768.0 - 0.5;
    return (float)(0.02 * s + 0.0003 * noise);
  }
  double t_ = 0;
};

struct Event { long sample; bool on; int note; };
struct Log : MidiSink {
  long now = 0; std::vector<Event> ev;
  void noteOn(uint8_t, uint8_t n, uint8_t) override { ev.push_back({now, true, n}); }
  void noteOff(uint8_t, uint8_t n) override { ev.push_back({now, false, n}); }
  void pitchBend(uint8_t, int) override {}
};

// Spielt eine Folge (MIDI-Note, ms; -1 = Pause) durch Analyzer + Engine.
struct Run {
  Log log; Engine eng{log}; Analyzer an; Voice v; long n = 0;
  std::vector<long> starts;   // Sample, an dem jeder Abschnitt beginnt
  void play(const std::vector<std::pair<int,int>>& seq) {
    float hop[HOP];
    for (auto [note, ms] : seq) {
      starts.push_back(n);
      long len = (long)ms * SAMPLE_RATE / 1000;
      float hz = note > 0 ? 440.0f * powf(2, (note - 69) / 12.0f) : 0;
      for (long i = 0; i < len; i += HOP) {
        for (int k = 0; k < HOP; ++k) hop[k] = note > 0 ? v.next(hz) : v.next(1) * 0.0f + 0.00002f * ((rand() % 200) - 100) / 100;
        n += HOP; log.now = n;
        an.push(hop, eng.cfg.gateDb);
        eng.process(an.lastHz, an.lastConfidence, an.lastLevelDb);
      }
    }
    eng.allOff();
  }
  // Abschnitte mit Lautstärkeverlauf: amp0 -> amp1 (linear, 1 = normal, 0 = Stille), tremoloDb = Lautstärke-Schwankung
  struct Seg { int note; int ms; float amp0, amp1, tremoloDb; };
  void playEnv(const std::vector<Seg>& segs) {
    float hop[HOP];
    for (auto& g : segs) {
      starts.push_back(n);
      long len = (long)g.ms * SAMPLE_RATE / 1000;
      float hz = 440.0f * powf(2, (g.note - 69) / 12.0f);
      for (long i = 0; i < len; i += HOP) {
        for (int k = 0; k < HOP; ++k) {
          float pos = (float)(i + k) / len;
          float amp = g.amp0 + (g.amp1 - g.amp0) * pos;
          if (g.tremoloDb > 0) amp *= powf(10, g.tremoloDb / 20 * sinf(2 * M_PI * 5.5f * (n + k) / SAMPLE_RATE));
          float voice = v.next(hz);                       // Phase läuft weiter, wie beim Instrument
          hop[k] = amp * voice + 0.00002f * ((rand() % 200) - 100) / 100;
        }
        n += HOP; log.now = n;
        an.push(hop, eng.cfg.gateDb);
        eng.process(an.lastHz, an.lastConfidence, an.lastLevelDb);
      }
    }
    eng.allOff();
  }
  int countOn(int note) const { int c = 0; for (auto& e : log.ev) if (e.on && e.note == note) c++; return c; }
  std::string text() const {
    std::string s;
    for (auto& e : log.ev) s += (e.on ? "+" : "-") + nn(e.note) + " ";
    return s;
  }
};

static double ms(long samples) { return samples * 1000.0 / SAMPLE_RATE; }

void testPitch() {
  printf("Tonhoehe (stabiler Ton, 300 ms):\n");
  float freqs[] = {82.41f, 110.0f, 146.83f, 220.0f, 329.63f, 440.0f, 659.25f, 880.0f, 1046.5f, 1568.0f, 2093.0f, 2349.3f};
  for (int formant = 0; formant < 2; ++formant) {
    for (float f : freqs) {
      if (formant && f > 300) continue;  // Formant-Test nur für tiefe Stimmen
      Analyzer an; Voice v; v.formant = formant; v.vibrato = 0;
      float hop[HOP];
      for (int h = 0; h < 300 * SAMPLE_RATE / 1000 / HOP; ++h) {
        for (int k = 0; k < HOP; ++k) hop[k] = v.next(f);
        an.push(hop, -60);
      }
      float cents = an.lastHz > 0 ? 1200 * log2f(an.lastHz / f) : 9999;
      printf("  %s%7.2f Hz -> %7.2f Hz  (%+6.1f Cent, Konfidenz %.2f)\n", formant ? "Vokal a " : "        ", f, an.lastHz, cents, an.lastConfidence);
      CHECK(fabsf(cents) < 25, "Tonhoehe daneben");
    }
  }
}

void testLatency() {
  printf("\nLatenz (Ton beginnt -> Note-On), ohne I2S-Puffer:\n");
  int notes[] = {40, 45, 52, 57, 64, 69, 76, 81, 88};
  double worst = 0;
  for (int note : notes) {
    Run r; r.eng.cfg.mode = MODE_MONO;
    r.play({{-1, 200}, {note, 300}, {note + 3, 300}, {-1, 200}});
    long on1 = -1, on2 = -1;
    for (auto& e : r.log.ev) {
      if (e.on && e.note == note && on1 < 0) on1 = e.sample;
      if (e.on && e.note == note + 3 && on2 < 0) on2 = e.sample;
    }
    double a = on1 >= 0 ? ms(on1 - r.starts[1]) : 999, b = on2 >= 0 ? ms(on2 - r.starts[2]) : 999;
    printf("  %-4s Einsatz %5.1f ms   Wechsel zu %-4s %5.1f ms\n", nn(note).c_str(), a, nn(note + 3).c_str(), b);
    if (a > worst) worst = a;
    if (b > worst) worst = b;
    CHECK(on1 >= 0 && on2 >= 0, "Note nicht erkannt");
    // Keine falschen Zwischennoten (Oktavfehler etc.)
    int ons = 0; for (auto& e : r.log.ev) if (e.on) ons++;
    CHECK(ons == 2, ("Falsche Zwischennoten: " + r.text()).c_str());
  }
  printf("  schlechtester Wert: %.1f ms\n", worst);
}

void testModes() {
  printf("\nModi (E-Moll-Pentatonik, gesungen: E G A H D, dann F#):\n");
  std::vector<std::pair<int,int>> riff = {{-1,100},{64,250},{67,250},{69,250},{71,250},{74,250},{66,250},{-1,200}};
  const char* names[] = {"Mono", "Powerchord", "Grundton-Akkord"};
  for (int m = 0; m < 3; ++m) {
    Run r; r.eng.cfg.mode = (Mode)m; r.eng.cfg.key = 4; r.eng.cfg.scale = SCALE_MIN_PENTA;
    r.play(riff);
    printf("  %s:\n    %s\n", names[m], r.text().c_str());
  }
  // Akkordwahl im Grundton-Modus prüfen
  Config c; c.key = 4; c.scale = SCALE_MIN_PENTA;
  auto q = [](const Chord& x) -> std::string {
    if (x.iv[1] == 4 && x.iv[2] == 7) return "";
    if (x.iv[1] == 3 && x.iv[2] == 7) return "m";
    if (x.iv[1] == 3 && x.iv[2] == 6) return "dim";
    if (x.iv[1] == 7) return "5";
    return "?";
  };
  printf("  Grundton -> Akkord in E-Moll: ");
  std::string all;
  for (int pc : {4, 6, 7, 9, 11, 0, 2, 5}) { Chord x = rootChord(pc, c); all += std::string(NN[pc]) + "->" + NN[x.root] + q(x) + " "; }
  printf("%s\n", all.c_str());
  CHECK(all == "E->Em F#->F#dim G->G A->Am H->Hm C->C D->D F->F5 ", "Grundton-Akkorde falsch");
  Config cd; cd.key = 0; cd.scale = SCALE_IONIAN;
  std::string dur;
  for (int pc : {0, 2, 4, 5, 7, 9, 11}) { Chord x = rootChord(pc, cd); dur += std::string(NN[pc]) + q(x) + " "; }
  printf("  Grundton -> Akkord in C-Dur:  %s\n", dur.c_str());
  CHECK(dur == "C Dm Em F G Am Hdim ", "C-Dur-Stufen falsch");
}

void testArticulation() {
  printf("\nAnstoss-Erkennung (gleiche Tonhoehe, neue Note):\n");
  struct Case { const char* name; std::vector<Run::Seg> segs; int note; int expect; bool retrig; };
  const int G5 = 79, G4 = 67;
  std::vector<Case> cases = {
    {"Tin Whistle, 3x G mit 30-ms-Luecke", {{G5,300,1,1,0},{G5,30,0,0,0},{G5,300,1,1,0},{G5,30,0,0,0},{G5,300,1,1,0},{G5,100,0,0,0}}, G5, 3, true},
    {"Tin Whistle, 3x G mit 20-ms-Luecke", {{G5,300,1,1,0},{G5,20,0,0,0},{G5,300,1,1,0},{G5,20,0,0,0},{G5,300,1,1,0},{G5,100,0,0,0}}, G5, 3, true},
    {"Silben ohne Pause (-12 dB fuer 40 ms)", {{G4,300,1,1,0},{G4,40,0.25f,0.25f,0},{G4,300,1,1,0},{G4,100,0,0,0}}, G4, 2, true},
    {"Gesang mit Tremolo +-3 dB, 1,5 s", {{G4,1500,1,1,3},{G4,100,0,0,0}}, G4, 1, true},
    {"Ausklingen ueber 1 s (-20 dB)", {{G4,300,1,1,0},{G4,1000,1,0.1f,0},{G4,100,0,0,0}}, G4, 1, true},
    {"Lange Note, 2 s ruhig", {{G5,2000,1,1,0},{G5,100,0,0,0}}, G5, 1, true},
    {"3x G mit Luecke, Erkennung AUS", {{G5,300,1,1,0},{G5,30,0,0,0},{G5,300,1,1,0},{G5,30,0,0,0},{G5,300,1,1,0},{G5,100,0,0,0}}, G5, 1, false},
  };
  for (auto& c : cases) {
    Run r; r.eng.cfg.retrigger = c.retrig; r.eng.cfg.mode = MODE_MONO;
    r.playEnv(c.segs);
    int got = r.countOn(c.note);
    printf("  %-40s %d Noten (erwartet %d)%s\n", c.name, got, c.expect, got == c.expect ? "" : "   <--");
    CHECK(got == c.expect, c.name);
    // Note-On und Note-Off müssen sich abwechseln (nie zwei Note-On ohne Off dazwischen)
    int open = 0; bool ok = true;
    for (auto& e : r.log.ev) { open += e.on ? 1 : -1; if (open > 1 || open < 0) ok = false; }
    CHECK(ok && open == 0, "An/Aus nicht sauber gepaart");
  }
  // Zunge stoesst an, Finger wechseln erst danach: keine Geisternote der alten Tonhoehe
  const int H5 = 83;
  struct Seq { const char* name; std::vector<Run::Seg> segs; std::string expect; };
  std::vector<Seq> seqs = {
    {"G -> H mit 20 ms Zungenstoss",      {{G5,400,1,1,0},{G5,20,0,0,0},{H5,400,1,1,0},{H5,100,0,0,0}}, "+G5 -G5 +H5 -H5 "},
    {"G -> H, Finger 15 ms nach Zunge",   {{G5,400,1,1,0},{G5,20,0,0,0},{G5,15,1,1,0},{H5,400,1,1,0},{H5,100,0,0,0}}, "+G5 -G5 +H5 -H5 "},
    {"G -> H, Finger 30 ms nach Zunge",   {{G5,400,1,1,0},{G5,20,0,0,0},{G5,30,1,1,0},{H5,400,1,1,0},{H5,100,0,0,0}}, "+G5 -G5 +H5 -H5 "},
    {"G -> H, Nachhall -20 dB in Luecke", {{G5,400,1,1,0},{G5,25,0.1f,0.1f,0},{H5,400,1,1,0},{H5,100,0,0,0}}, "+G5 -G5 +H5 -H5 "},
    {"G -> H, Finger 40 ms nach Zunge",   {{G5,400,1,1,0},{G5,20,0,0,0},{G5,40,1,1,0},{H5,400,1,1,0},{H5,100,0,0,0}}, "+G5 -G5 +H5 -H5 "},
    {"A -> H, Zunge + langsamer Einsatz", {{81,400,1,1,0},{81,20,0,0,0},{H5,40,0.15f,1,0},{H5,400,1,1,0},{H5,100,0,0,0}}, "+A5 -A5 +H5 -H5 "},
    {"A -> H mit Ansprech-Chiff der Floete",{{81,400,0.8f,0.8f,0},{81,20,0,0,0},{H5,40,1,1,0},{H5,30,0.3f,0.3f,0},{H5,400,0.8f,0.8f,0},{H5,100,0,0,0}}, "+A5 -A5 +H5 -H5 "},
  };
  for (auto& q : seqs) {
    Run r; r.playEnv(q.segs);
    printf("  %-40s %s%s\n", q.name, r.text().c_str(), r.text() == q.expect ? "" : "  <-- erwartet " );
    CHECK(r.text() == q.expect, q.name);
  }
  // Grundton-Akkord: Anstoss schlaegt den ganzen Akkord neu an
  Run r; r.eng.cfg.mode = MODE_CHORD; r.eng.cfg.key = 7; r.eng.cfg.scale = SCALE_IONIAN;
  r.playEnv({{G4,300,1,1,0},{G4,30,0,0,0},{G4,300,1,1,0},{G4,100,0,0,0}});
  int ons = 0; for (auto& e : r.log.ev) if (e.on) ons++;
  printf("  %-40s %d Note-Ons (erwartet 8 = 2x G-Dur)\n", "Grundton-Akkord, 2x G angestossen", ons);
  CHECK(ons == 8, "Akkord neu anschlagen");
}

void testSilence() {
  printf("\nRauschen/Stille erzeugt keine Noten: ");
  Run r; r.play({{-1, 1000}});
  printf("%s\n", r.log.ev.empty() ? "ok" : r.text().c_str());
  CHECK(r.log.ev.empty(), "Noten aus Stille");
}

int main() {
  testPitch();
  testLatency();
  testModes();
  testArticulation();
  testSilence();
  Config b; b.key = 0; b.scale = SCALE_IONIAN;
  printf("\nEinrasten (C-Dur, 61.4 = C#+40ct): %s\n", nn(snapToScale(61.4f, b)).c_str());
  CHECK(snapToScale(61.4f, b) == 62, "snap");
  printf("\n%s (%d Fehler)\n", fails ? "FEHLER" : "Alles ok", fails);
  return fails ? 1 : 0;
}
