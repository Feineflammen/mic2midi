#pragma once
#include <cstdint>
#include <vector>
typedef struct { uint8_t header, byte1, byte2, byte3; } midiEventPacket_t;
extern std::vector<midiEventPacket_t> simUsbIn, simUsbOut;
struct USBMIDI{ USBMIDI(){} USBMIDI(const char*){} void begin(){}
 bool writePacket(midiEventPacket_t* p){ simUsbOut.push_back(*p); return true;}
 bool readPacket(midiEventPacket_t* p){ if(simUsbIn.empty()) return false; *p=simUsbIn.front(); simUsbIn.erase(simUsbIn.begin()); return true;} };
