// Test der Akkorderkennung mit künstlichen Gitarren- und Klavierakkorden.
// Aufruf aus firmware/:  g++ -O2 -std=c++17 test/chord_test.cpp -o chord_test && ./chord_test
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "../Mic2MIDI/chord.h"
using namespace m2m;

static const char* NN[] = {"C","C#","D","D#","E","F","F#","G","G#","A","B","H"};
std::string chordName(const DetectedChord& c) {
  if (c.root < 0) return "-";
  if (c.type == 0) return std::string("(") + NN[c.root] + ")";
  return std::string(NN[c.root]) + CHORD_TYPES[c.type].sym;
}
int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("  FAIL: %s\n", msg); fails++; } } while (0)

// Gezupfte Saite / Klavierton: Obertöne mit Inharmonizität, höhere klingen schneller ab
struct Pluck {
  double f, start, amp, detune; bool piano; double end = 1e9;   // end: abgedämpft (neuer Anschlag)
  double sample(double t) const {
    double tt = t - start; if (tt < 0) return 0;
    double damp = t > end ? exp(-(t - end) / 0.025) : 1.0;            // Hand/neuer Anschlag dämpft in ~25 ms
    if (damp < 1e-4) return 0;
    double s = 0, f0 = f * pow(2, detune / 1200);
    for (int h = 1; h <= 12; ++h) {
      double fh = f0 * h * sqrt(1 + 0.0004 * h * h);          // leicht gestreckt wie bei Saiten
      if (fh > 7800) break;
      double a = piano ? 1.0 / pow(h, 1.6) : 1.0 / pow(h, 1.1);
      if (!piano && h % 5 == 0) a *= 0.3;                       // Anschlagpunkt dämpft manche Obertöne
      double decay = exp(-tt * (piano ? 1.2 : 0.8) * (1 + 0.35 * h));
      double attack = std::min(1.0, tt / 0.004);
      s += a * decay * attack * sin(2 * M_PI * fh * tt);
    }
    return amp * s * damp;
  }
};

struct Strum { std::string expect; std::vector<int> notes; };
static const std::vector<Strum> GUITAR = {
  {"E",     {40, 47, 52, 56, 59, 64}},
  {"Em",    {40, 47, 52, 55, 59, 64}},
  {"A",     {45, 52, 57, 61, 64}},
  {"Am",    {45, 52, 57, 60, 64}},
  {"C",     {48, 52, 55, 60, 64}},
  {"G",     {43, 47, 50, 55, 59, 67}},
  {"D",     {50, 57, 62, 66}},
  {"Dm",    {50, 57, 62, 65}},
  {"F",     {41, 48, 53, 57, 60, 65}},
  {"Hm",    {47, 54, 59, 62, 66}},
  {"E7",    {40, 47, 50, 56, 59, 64}},
  {"Am7",   {45, 52, 55, 60, 64}},
  {"Cmaj7", {48, 52, 55, 59, 64}},
  {"Dsus4", {50, 57, 62, 67}},
  {"Dsus2", {50, 57, 62, 64}},
  {"E5",    {40, 47, 52}},
};

static double hz(int midi) { return 440.0 * pow(2, (midi - 69) / 12.0); }

// Spielt eine Folge von Anschlägen; Rückgabe: erkannter Akkord je Zeitpunkt
struct Sim {
  ChordDetector det; std::vector<Pluck> plucks; unsigned seed = 7;
  std::vector<std::pair<double, std::string>> timeline;
  void strum(const std::vector<int>& notes, double t0, bool piano, double strumMs = 12) {
    for (auto& p : plucks) if (p.end > t0) p.end = t0;                // alte Saiten werden abgedämpft
    for (size_t i = 0; i < notes.size(); ++i) {
      seed = seed * 1103515245 + 12345;
      double det = (double)((int)((seed >> 16) % 21) - 10);   // ±10 Cent Verstimmung
      plucks.push_back({hz(notes[i]), t0 + i * strumMs / 1000.0, piano ? 0.02 : 0.025, det, piano});
    }
  }
  void run(double seconds) {
    float hop[HOP]; long n = 0; std::string last = "?";
    for (double t = 0; t < seconds; t += (double)HOP / SAMPLE_RATE) {
      for (int k = 0; k < HOP; ++k, ++n) {
        double tt = (double)n / SAMPLE_RATE, s = 0;
        for (auto& p : plucks) s += p.sample(tt);
        seed = seed * 1103515245 + 12345;
        hop[k] = (float)(s + 0.0003 * (((seed >> 16) & 0x7fff) / 32768.0 - 0.5));
      }
      if (det.push(hop, HOP)) {
        std::string name = chordName(det.stable);
        if (name != last) { timeline.push_back({(double)n / SAMPLE_RATE, name}); last = name; }
      }
    }
  }
};

int main() {
  printf("Einzelne Akkorde (Gitarre, angeschlagen bei 0,2 s):\n");
  int ok = 0; double latSum = 0, latMax = 0;
  for (int piano = 0; piano < 2; ++piano) {
    if (piano) printf("Einzelne Akkorde (Klavier, alle Töne gleichzeitig):\n");
    for (auto& c : GUITAR) {
      Sim s; s.strum(c.notes, 0.2, piano, piano ? 0 : 12); s.run(1.2);
      double firstOk = -1; std::string seen;
      for (auto& [t, name] : s.timeline) { seen += name + " "; if (name == c.expect && firstOk < 0) firstOk = t; }
      std::string final = s.timeline.empty() ? "-" : s.timeline.back().second;
      bool good = firstOk >= 0;
      // Nach dem Treffer darf nichts Falsches mehr kommen (Ausklingen zu "-" ist ok)
      bool wrongAfter = false; bool after = false;
      for (auto& [t, name] : s.timeline) { if (name == c.expect) after = true; else if (after && name != "-") wrongAfter = true; }
      double lat = good ? (firstOk - 0.2) * 1000 : 0;
      printf("  %-6s -> %-28s %s  %s\n", c.expect.c_str(), seen.c_str(), good ? "ok" : "FALSCH",
             good ? (std::to_string((int)lat) + " ms").c_str() : "");
      if (good && !wrongAfter) { ok++; latSum += lat; if (lat > latMax) latMax = lat; }
      CHECK(good && !wrongAfter, c.expect.c_str());
    }
  }
  int total = 2 * (int)GUITAR.size();
  printf("Treffer: %d von %d, Verzoegerung im Schnitt %.0f ms, hoechstens %.0f ms\n", ok, total, ok ? latSum / ok : 0, latMax);

  printf("\nRobustheit (Gitarre):\n");
  {
    static const std::vector<Strum> NEU = {   // nicht zum Abstimmen benutzt
      {"Gm", {43, 50, 55, 58, 62, 67}}, {"B", {46, 53, 58, 62, 65}}, {"C7", {48, 52, 58, 60, 64}},
      {"Em7", {40, 47, 50, 55, 59, 64}}, {"A7", {45, 52, 55, 61, 64}}, {"Dm7", {50, 57, 60, 65}},
      {"Fmaj7", {41, 48, 52, 57, 60, 64}}, {"G#", {44, 51, 56, 60, 63, 68}}, {"C#m", {49, 56, 61, 64, 68}},
      {"Hdim", {47, 53, 59, 62}}, {"Caug", {48, 52, 56, 60}}, {"Asus4", {45, 52, 57, 62, 64}}, {"F#", {42, 49, 54, 58, 61, 66}},
    };
    // strict: kein falscher Akkord vor oder nach dem richtigen
    // sameRootOk: vorher darf derselbe Grundton in anderer Art auftauchen (langsamer Strum: erst Grundton+Quinte)
    auto run = [&](const char* title, const std::vector<Strum>& set, double detuneScale, double noise, double amp, double strumMs, bool sameRootOk) {
      int ok = 0; std::string wrong;
      for (auto& c : set) {
        Sim s; s.strum(c.notes, 0.2, false, strumMs);
        for (auto& p : s.plucks) { p.detune *= detuneScale; p.amp *= amp; }
        float hop[HOP]; long n = 0; bool got = false, bad = false; std::string final = "-";
        for (double t = 0; t < 1.2; t += (double)HOP / SAMPLE_RATE) {
          for (int k = 0; k < HOP; ++k, ++n) { double tt = (double)n / SAMPLE_RATE, v = 0; for (auto& p : s.plucks) v += p.sample(tt);
            s.seed = s.seed * 1103515245 + 12345; hop[k] = (float)(v + noise * (((s.seed >> 16) & 0x7fff) / 32768.0 - 0.5)); }
          if (s.det.push(hop, HOP)) {
            const DetectedChord& st = s.det.stable; std::string nm = chordName(st);
            if (nm == "-") continue;
            if (nm == c.expect) got = true;
            else if (got) bad = true;
            else if (!(sameRootOk && st.root == ((c.notes[0] % 12)))) bad = true;
          }
        }
        if (got && !bad) ok++; else wrong += c.expect + " ";
      }
      printf("  %-44s %2d/%zu %s%s\n", title, ok, set.size(), wrong.empty() ? "" : "falsch: ", wrong.c_str());
      CHECK(ok == (int)set.size(), title);
    };
    run("verstimmt (bis +-25 Cent)", GUITAR, 2.5, 0.0003, 1, 12, false);
    run("viel Rauschen (ca. 25 dB Abstand)", GUITAR, 1, 0.006, 1, 12, false);
    run("leiser Anschlag (-20 dB)", GUITAR, 1, 0.0003, 0.1, 12, false);
    run("langsamer Strum (40 ms/Saite, erst Grundton+Quinte)", GUITAR, 1, 0.0003, 1, 40, true);
    run("neue Akkorde, nicht zum Abstimmen benutzt", NEU, 1, 0.0003, 1, 12, false);
    run("neue Akkorde, verstimmt + Rauschen", NEU, 2.5, 0.004, 1, 12, false);
  }

  printf("\nAkkordfolge G - D - Em - C, je 1 s (Gitarre):\n");
  {
    Sim s; const char* seq[] = {"G", "D", "Em", "C"};
    for (int i = 0; i < 4; ++i) for (auto& c : GUITAR) if (c.expect == seq[i]) s.strum(c.notes, 0.2 + i * 1.0, false);
    // vorherige Saiten abdämpfen: beim Wechsel klingen alte Töne schwächer weiter (realistisch: Hand dämpft)
    s.run(4.6);
    std::string seen; for (auto& [t, name] : s.timeline) { char b[64]; snprintf(b, 64, "%s(%.2fs) ", name.c_str(), t); seen += b; }
    printf("  %s\n", seen.c_str());
    std::string names; for (auto& [t, name] : s.timeline) if (name != "-") names += name + " ";
    CHECK(names == "G D Em C ", "Folge G D Em C");
  }

  printf("\nKein Akkord bei Einzelton und Stille:\n");
  {
    Sim s; s.plucks.push_back({hz(57), 0.2, 0.03, 0, false}); s.run(1.0);
    std::string seen; for (auto& [t, name] : s.timeline) seen += name + " ";
    printf("  Einzelton A3: %s\n", seen.empty() ? "-" : seen.c_str());
    bool chord = false; for (auto& [t, name] : s.timeline) if (name != "-" && name[0] != '(') chord = true;
    CHECK(!chord, "Einzelton darf keinen Akkord ergeben");
    Sim q; q.run(1.0);
    printf("  Stille: %s\n", q.timeline.empty() ? "-" : q.timeline.back().second.c_str());
    CHECK(q.timeline.empty() || q.timeline.back().second == "-", "Stille");
  }
  printf("\n%s (%d Fehler)\n", fails ? "FEHLER" : "Alles ok", fails);
  return fails ? 1 : 0;
}
