#pragma once
#include <cstdint>
struct ESPUSB{ void productName(const char*){} void manufacturerName(const char*){} bool VID(uint16_t){return true;} bool PID(uint16_t){return true;} bool begin(){return true;} }; extern ESPUSB USB;
