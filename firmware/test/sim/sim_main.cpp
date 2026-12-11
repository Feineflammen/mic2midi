// Gerätesimulation: ersetzt Arduino/ESP-IDF durch Attrappen, damit die komplette Firmware auf dem PC läuft.
#include <cstdio>
#include <vector>
#include <string>
#include "Arduino.h"
#include "USBMIDI.h"
#include "USB.h"
uint32_t simMs=0; int simButton=0; float simHz=0; uint8_t simLed[3]; float simChord[8]; int simChordN=0;
HS Serial, Serial1; ESPUSB USB;
std::vector<midiEventPacket_t> simUsbIn, simUsbOut;
void setup(); void loop();
static int fails=0;
#define CHECK(c,msg) do{ if(!(c)){ printf("  FAIL: %s\n",msg); fails++; } }while(0)

// SysEx als USB-Pakete einspeisen (so wie Windows es schickt)
void sendSysex(std::vector<uint8_t> m){ size_t i=0; while(i<m.size()){ size_t left=m.size()-i; midiEventPacket_t p{0,0,0,0};
  if(left>3){p.header=4;p.byte1=m[i];p.byte2=m[i+1];p.byte3=m[i+2];i+=3;} else {p.header=4+left;p.byte1=m[i];if(left>1)p.byte2=m[i+1];if(left>2)p.byte3=m[i+2];i=m.size();}
  simUsbIn.push_back(p);} }
// Ausgehende Pakete -> Byte-Strom; SysEx und Notenereignisse trennen
std::vector<std::vector<uint8_t>> takeSysex(){ std::vector<std::vector<uint8_t>> out; std::vector<uint8_t> cur;
  for(auto&p:simUsbOut){ int cin=p.header&15; int n= cin==4||cin==7?3: cin==6?2: cin==5?1:0; if(!n) continue; uint8_t b[3]={p.byte1,p.byte2,p.byte3};
    for(int i=0;i<n;i++){ if(b[i]==0xF0) cur.clear(); cur.push_back(b[i]); if(b[i]==0xF7) out.push_back(cur);} }
  simUsbOut.clear(); return out; }
std::string hex(const std::vector<uint8_t>& v){ std::string s; char t[4]; for(auto b:v){ snprintf(t,4,"%02X ",b); s+=t;} return s; }
void run(int ms){ for(int t=0;t<ms;t+=8) loop(); }

int main(){
  setup(); run(100); simUsbOut.clear();
  printf("Version:      "); sendSysex({0xF0,0x7D,0x4D,0x32,0x7F,0xF7}); run(16); auto r=takeSysex(); for(auto&m:r) printf("%s\n",hex(m).c_str());
  CHECK(r.size()==1 && r[0].size()==9 && r[0][4]==0x7F,"Version");
  printf("Config:       "); sendSysex({0xF0,0x7D,0x4D,0x32,0x10,0xF7}); run(16); r=takeSysex(); for(auto&m:r) printf("%s\n",hex(m).c_str());
  CHECK(r.size()==1 && r[0].size()==16 && r[0][5]==4 && r[0][6]==10 && r[0][14]==1,"Config Standard (E, Moll-Penta, Anstoss an)");
  printf("A-Blues:      "); sendSysex({0xF0,0x7D,0x4D,0x32,0x01,9,11,1,0xF7}); run(16); r=takeSysex(); for(auto&m:r) printf("%s\n",hex(m).c_str());
  CHECK(r.size()==1 && r[0][5]==9 && r[0][6]==11 && r[0][7]==1,"Tonart setzen + Rueckmeldung");
  printf("Kanaele 2/3:  "); sendSysex({0xF0,0x7D,0x4D,0x32,0x05,2,3,0xF7}); run(16); r=takeSysex(); for(auto&m:r) printf("%s\n",hex(m).c_str());
  CHECK(r.size()==1 && r[0][12]==2 && r[0][13]==3,"Kanaele");
  printf("Anstoss aus:  "); sendSysex({0xF0,0x7D,0x4D,0x32,0x06,0,0xF7}); run(16); r=takeSysex(); for(auto&m:r) printf("%s\n",hex(m).c_str());
  CHECK(r.size()==1 && r[0][14]==0,"Anstoss-Erkennung aus");
  printf("Anstoss an:   "); sendSysex({0xF0,0x7D,0x4D,0x32,0x06,1,0xF7}); run(16); r=takeSysex(); for(auto&m:r) printf("%s\n",hex(m).c_str());
  CHECK(r.size()==1 && r[0][14]==1,"Anstoss-Erkennung an");
  printf("Modus 2:      "); sendSysex({0xF0,0x7D,0x4D,0x32,0x02,2,0xF7}); run(16); r=takeSysex(); for(auto&m:r) printf("%s\n",hex(m).c_str());
  CHECK(r.size()==1 && r[0][8]==2,"Modus");
  // Singen: D4 (293.7 Hz) -> in A-Blues (Elternskala A-Moll) Grundton D -> Dm auf Kanal 3
  simHz=293.66f; run(200); simHz=0; run(150);
  std::string notes; for(auto&p:simUsbOut){ int st=p.byte1&0xF0; if(st==0x90) notes+="+"+std::to_string(p.byte2)+"/ch"+std::to_string((p.byte1&15)+1)+" "; if(st==0x80) notes+="-"+std::to_string(p.byte2)+" "; }
  simUsbOut.clear(); printf("Gesungen D4:  %s\n",notes.c_str());
  CHECK(notes.find("+50/ch3")!=std::string::npos && notes.find("+53/ch3")!=std::string::npos && notes.find("+57/ch3")!=std::string::npos,"Dm-Akkord auf Kanal 3 (D3 F3 A3)");
  // Tonart einsingen: Taste 1,5 s halten, G singen, loslassen
  simButton=1; run(1100); bool white = simLed[0]==35&&simLed[1]==35; simHz=196.0f; run(300); simHz=0; run(100); simButton=0; run(50);
  r=takeSysex(); printf("Tonart G gesungen: LED weiss=%s, ", white?"ja":"nein");
  std::vector<uint8_t> last = r.empty()? std::vector<uint8_t>() : r.back(); printf("%s\n",hex(last).c_str());
  CHECK(white,"LED weiss beim Einsingen"); CHECK(!last.empty() && last[5]==7,"Tonart G uebernommen");
  int noteMsgs=0; for(auto&p:simUsbOut){ int st=p.byte1&0xF0; if(st==0x90) noteMsgs++; } simUsbOut.clear();
  printf("Waehrend Einsingen stumm: %s\n", noteMsgs==0?"ja":"nein"); CHECK(noteMsgs==0,"stumm beim Einsingen");
  // Kurz druecken -> Modus wechselt 2 -> 0
  simButton=1; run(100); simButton=0; run(500); r=takeSysex(); printf("Kurz gedrueckt: Modus %d\n", r.empty()?-1:r.back()[8]);
  CHECK(!r.empty() && r.back()[8]==3,"Moduswechsel per Taste (2 -> 3)");
  simButton=1; run(100); simButton=0; run(500); r=takeSysex(); printf("Nochmal:      Modus %d\n", r.empty()?-1:r.back()[8]);
  CHECK(!r.empty() && r.back()[8]==0,"Moduswechsel per Taste (3 -> 0, vier Modi)");
  // Modus 3: Akkord erkennen. Am (A2 E3 A3 C4 E4) hineinspielen
  printf("Modus 3:      "); sendSysex({0xF0,0x7D,0x4D,0x32,0x02,3,0xF7}); run(16); r=takeSysex(); for(auto&m:r) printf("%s\n",hex(m).c_str());
  CHECK(r.size()==1 && r[0][8]==3,"Modus Akkord erkennen");
  run(300);   // grüne Bestätigung abwarten
  bool orange = simLed[0]==60 && simLed[1]==22; printf("LED orange:   %s\n", orange?"ja":"nein"); CHECK(orange,"LED orange");
  float am[] = {110.0f, 164.81f, 220.0f, 261.63f, 329.63f}; for(int i=0;i<5;i++) simChord[i]=am[i]; simChordN=5;
  run(800); simChordN=0; run(500);
  std::string ch; for(auto&p:simUsbOut){ int st=p.byte1&0xF0; if(st==0x90) ch+="+"+std::to_string(p.byte2)+"/ch"+std::to_string((p.byte1&15)+1)+" "; if(st==0x80) ch+="-"+std::to_string(p.byte2)+" "; }
  simUsbOut.clear(); printf("Am gespielt:  %s\n", ch.c_str());
  CHECK(ch.find("+45/ch3")!=std::string::npos && ch.find("+57/ch3")!=std::string::npos && ch.find("+60/ch3")!=std::string::npos && ch.find("+52/ch3")!=std::string::npos, "Am erkannt (A2 + A3 C4 E3) auf Kanal 3");
  CHECK(ch.find("-45")!=std::string::npos, "Akkord endet bei Stille");
  int ons=0; for(size_t i=0;i<ch.size();i++) if(ch[i]=='+') ons++;
  CHECK(ons==4, "genau ein Akkord, keine Fehlerkennungen");
  printf("\n%s (%d Fehler)\n", fails?"FEHLER":"Alles ok", fails); return fails?1:0;
}
