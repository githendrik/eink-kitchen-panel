#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "kitchen.h"

enum class Screen { Day, Night, ChargeMe, Maintenance, Off };

// Today's production/consumption chart; present only on the day view when the
// history is dated today.
struct ChartView {
    bool present = false;
    int startMin = 360, stepMin = 5;  // bins: minutes after local midnight
    std::vector<int> pvW, loadW;      // per bin, -1 = no data
    int nowMin = 0;                   // minutes after local midnight
    int scaleKw = 1;                  // larger peak rounded up; odd values above 4 go to the next even
    std::vector<int> ticksKw;         // y-axis steps below the top, descending ({4, 2} for 6 kW)
    std::string totalsText;           // "Erzeugt 40 kWh · Verbraucht 12 kWh"
};

struct View {
    Screen screen = Screen::Day;
    std::string pvText;      // "2.4 kW"
    std::string houseText, gridText;
    int pvW = 0, loadW = 0, gridW = 0;  // raw values, hashed after rounding
    int batterySoc = 0;
    std::string batteryArrow;  // "↑" charging, "↓" discharging, "" idle
    bool solarMissing = false, solarStale = false;
    std::string solarStandText;  // "Stand 07:15"
    bool warnGridImport = false, warnHomeBatteryLow = false, warnPanelBattery = false, dataStale = false;
    std::string staleText;  // "Stand 07:15" when dataStale
    std::string updatedAt;  // "06:40", excluded from fingerprint
    std::string producedText;  // "Heute erzeugt: 40 kWh" when history is dated today, else ""
    ChartView chart;
};

// lastSuccessUtc == 0 means "never fetched": dataStale stays false.
View buildDayView(const Kitchen& k, int64_t nowUtc, const char* tz, int panelBatteryPct, int64_t lastSuccessUtc);
View buildNightView(const Kitchen& k, int64_t nowUtc, const char* tz, int panelBatteryPct);

// FNV-1a over rounded values, flags and texts; excludes updatedAt and clock times.
uint32_t fingerprint(const View& v);
