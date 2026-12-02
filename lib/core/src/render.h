#pragma once
#include <string>

#include "canvas.h"
#include "view.h"

struct MaintInfo {
    std::string ip, version, ssid, updateText;
    int batteryMv = 0, batteryPct = 0;
    std::string lastFetch;
};

void renderDay(Canvas& c, const View& v);
void renderNight(Canvas& c, const View& v);
void renderChargeMe(Canvas& c);
void renderOff(Canvas& c);  // standby: "Aus", how to switch back on
void renderMaintenance(Canvas& c, const MaintInfo& m);
