#pragma once
#include <string>
// Setters the trainer window drives (added to the upstream feature files).
void WeatherControl(bool hold, float temp, float rain, float snow, bool holdHour, float hour);
void WeatherSeason(int season);
void BlastControl(bool charges, bool noDelay, bool noSafety, float drill, float size);
void TruckFill(const char* material, float m3);
std::string TruckStatus();
void CompactControl(bool on);
void FlyControl(bool on);
