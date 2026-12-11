#pragma once
#include <cstdint>
struct Preferences{ bool begin(const char*,bool){return true;} void putUChar(const char*,uint8_t){} void putBool(const char*,bool){} void putFloat(const char*,float){}
uint8_t getUChar(const char*,uint8_t d){return d;} bool getBool(const char*,bool d){return d;} float getFloat(const char*,float d){return d;} };
