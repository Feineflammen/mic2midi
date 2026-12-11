#pragma once
#include <cstdint>
#include <cstring>
#include <cstddef>
#include <cstdio>
#include <cmath>
#define LOW 0
#define INPUT_PULLUP 2
#define SERIAL_8N1 0
#define ESP_ARDUINO_VERSION_VAL(a,b,c) ((a<<16)|(b<<8)|c)
#define ESP_ARDUINO_VERSION ESP_ARDUINO_VERSION_VAL(4,0,0)
extern uint32_t simMs; extern int simButton;
inline uint32_t millis(){return simMs;} inline uint32_t micros(){return simMs*1000;}
inline void pinMode(int,int){} inline int digitalRead(int){return simButton?0:1;}
extern uint8_t simLed[3];
inline void rgbLedWrite(uint8_t,uint8_t r,uint8_t g,uint8_t b){simLed[0]=r;simLed[1]=g;simLed[2]=b;}
struct HS{ void begin(unsigned long){} void begin(unsigned long,int,int,int){} size_t write(const uint8_t*,size_t n){return n;} void println(const char*){} };
extern HS Serial, Serial1;
