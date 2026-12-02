#include "render.h"

#include <algorithm>
#include <cstdio>

#include "cat_bitmap.h"
#include "chart.h"
#include "text.h"

namespace {
constexpr int kMargin = 12;
// Bottom of the yellow banner (24 px warning bar + 91 px compact banner = same).
// The panel's bezel shades the top ~20 px, so the banner content sits 12 px
// lower, and the banner is tall enough for the same yellow gap below it.
constexpr int kBannerH = 115;
constexpr int kCompactH = kBannerH - 24;
constexpr int kPlotTop = kBannerH + 8;

// 12x12 arrow; dir 0=right 1=left 2=up 3=down. (x, y) is the top-left.
void arrow(Canvas& c, int x, int y, int dir, Color col) {
    for (int u = 0; u < 12; u++) {
        int half = u < 6 ? 1 : 6 - (u - 6);  // shaft 2 px thick, head tapers
        for (int v = 6 - half; v < 6 + half; v++) {
            int px, py;
            switch (dir) {
                case 0: px = u; py = v; break;
                case 1: px = 11 - u; py = v; break;
                case 2: px = v; py = 11 - u; break;
                default: px = v; py = u; break;
            }
            c.pixel(x + px, y + py, col);
        }
    }
}

int center(int w) { return (Canvas::W - w) / 2; }

void centered(Canvas& c, int y, Font f, const char* s, Color col) {
    drawText(c, center(textWidth(f, s)), y, f, s, col);
}

// Draws text, returns x after it.
int put(Canvas& c, int x, int y, Font f, const std::string& s, Color col, int maxW = 0) {
    return x + drawText(c, x, y, f, s.c_str(), col, maxW);
}

void splitUnit(const std::string& s, std::string& num, std::string& unit) {
    size_t p = s.find(' ');
    num = s.substr(0, p);
    unit = p == std::string::npos ? "" : s.substr(p + 1);
}

// "Netz → 1.1 kW": draws label, arrow shape, value.
void drawGrid(Canvas& c, int x, int y, const std::string& text, Color col) {
    int dir = -1;
    size_t at = std::string::npos;
    const char* arrows[] = {"→", "←"};
    for (int i = 0; i < 2; i++) {
        size_t p = text.find(arrows[i]);
        if (p != std::string::npos) {
            at = p;
            dir = i;
        }
    }
    if (at == std::string::npos) {
        put(c, x, y, Font::Body, text, col);
        return;
    }
    std::string pre = text.substr(0, at), post = text.substr(at + 3);
    x = put(c, x, y, Font::Body, pre, col);
    arrow(c, x, y - 11, dir, col);
    x += 12;
    put(c, x, y, Font::Body, post, col);
}

void drawBanner(Canvas& c, const View& v, int top, bool compact) {
    int bh = compact ? kCompactH : kBannerH;
    c.fillRect(0, top, Canvas::W, bh, Color::Yellow);
    c.fillRect(0, top + bh - 3, Canvas::W, 3, Color::Black);
    top += compact ? 9 : 12;

    drawText(c, kMargin, top + (compact ? 15 : 20), Font::BodyBold, "Solar", Color::Black);
    int numBase = top + (compact ? 58 : 68);
    if (v.solarMissing) {
        drawText(c, kMargin, numBase - 12, Font::Title, "keine Daten", Color::Red, 370);
        return;
    }
    if (v.solarStale)
        drawText(c, kMargin + 60, top + (compact ? 15 : 20), Font::Small, v.solarStandText.c_str(), Color::Red, 120);
    std::string num, unit;
    splitUnit(v.pvText, num, unit);
    int x = put(c, kMargin, numBase, Font::Huge, num, Color::Black, 150);
    put(c, x + 4, numBase, Font::Title, unit, Color::Black);

    const int rx = 205;
    int p = compact ? 17 : 20;
    int b1 = top + (compact ? 15 : 22);
    put(c, rx, b1, Font::Body, v.houseText, Color::Black, 190);
    drawGrid(c, rx, b1 + p, v.gridText, v.warnGridImport ? Color::Red : Color::Black);
    Color bc = v.warnHomeBatteryLow ? Color::Red : Color::Black;
    char buf[24];
    snprintf(buf, sizeof buf, "Akku %d%%", v.batterySoc);
    int ax = put(c, rx, b1 + 2 * p, Font::Body, buf, bc);
    if (v.batteryArrow == "↑") arrow(c, ax + 6, b1 + 2 * p - 11, 2, bc);
    if (v.batteryArrow == "↓") arrow(c, ax + 6, b1 + 2 * p - 11, 3, bc);
    int by = b1 + 2 * p + 5, bw = 180;
    c.rect(rx, by, bw, 12, Color::Black);
    c.rect(rx + 1, by + 1, bw - 2, 10, Color::Black);
    int soc = v.batterySoc < 0 ? 0 : (v.batterySoc > 100 ? 100 : v.batterySoc);
    c.fillRect(rx + 2, by + 2, (bw - 4) * soc / 100, 8, bc);
}

// Production/consumption chart, edge to edge, from plotTop down to the baseline
// at y 272 with hour labels below (layout in docs/architecture.md).
void drawChart(Canvas& c, const ChartView& ch, int plotTop) {
    const int x0 = 0, w = Canvas::W;  // 400 columns = 06:00-22:00
    const int bottom = 271, top = plotTop;
    const int plotH = bottom - top + 1;

    // Row of the top pixel for height h; h = 0 is the baseline row.
    auto rowOf = [&](int h) { return bottom + 1 - h; };
    std::vector<ChartColumn> cols = chartColumns(ch, w, plotH);
    bool prev = false;
    int prevPv = 0, prevLoad = 0;
    for (int x = 0; x < w; x++) {
        const ChartColumn& col = cols[x];
        int px = x0 + x;
        if (!col.hasData) {
            prev = false;
            continue;
        }
        if (col.pvH > 0) c.fillRect(px, rowOf(col.pvH), 1, col.pvH, Color::Yellow);
        if (col.loadH > col.pvH) c.fillRect(px, rowOf(col.loadH), 1, col.loadH - col.pvH, Color::Red);
        int a = rowOf(col.pvH), b = prev ? rowOf(prevPv) : a;
        for (int y = std::min(a, b); y <= std::max(a, b); y++) c.pixel(px, y, Color::Black);
        a = rowOf(col.loadH);
        b = prev ? rowOf(prevLoad) : a;
        for (int y = std::max(top, std::min(a, b) - 1); y <= std::max(a, b); y++) c.pixel(px, y, Color::Black);
        prev = true;
        prevPv = col.pvH;
        prevLoad = col.loadH;
    }
    c.hline(x0, bottom + 1, w, Color::Black);
    if (ch.nowMin >= 6 * 60 && ch.nowMin < 22 * 60) {
        int nx = x0 + (ch.nowMin - 6 * 60) * w / (16 * 60);
        for (int y = top + plotH / 5; y <= bottom; y += 3) c.pixel(nx, y, Color::Black);  // lower 80 %
    }
    for (int hh = 6; hh <= 18; hh += 3) {
        char b[4];
        snprintf(b, sizeof b, "%02d", hh);
        int lx = x0 + (hh - 6) * w / 16;
        c.pixel(lx, bottom + 2, Color::Black);
        int tw = textWidth(Font::Small, b);
        drawText(c, hh == 6 ? lx + 1 : lx - tw / 2, 282, Font::Small, b, Color::Black);
    }
    // Y axis: a short tick at the left edge and the value on a white patch, so
    // it stays readable over the fill. Top label carries the unit and sits
    // below its tick; the steps are centred on theirs.
    auto label = [&](int kw, bool topLabel) {
        int row = rowOf(kw * plotH / ch.scaleKw);
        if (row < top) row = top;
        std::string s = std::to_string(kw) + (topLabel ? " kW" : "");
        int tw = textWidth(Font::Small, s.c_str());
        int base = topLabel ? row + 11 : row + 4;
        c.fillRect(5, base - 10, tw + 4, 12, Color::White);
        drawText(c, 7, base, Font::Small, s.c_str(), Color::Black);
        c.hline(0, row, 4, Color::Black);
    };
    label(ch.scaleKw, true);
    for (int kw : ch.ticksKw) label(kw, false);
}

// Footer under the chart: totals left (or the red stale note), update time right.
void drawChartFooter(Canvas& c, const View& v) {
    const std::string& right = v.updatedAt;
    int rw = textWidth(Font::Small, right.c_str());
    int maxLeft = Canvas::W - 2 * kMargin - rw - 8;
    if (v.dataStale)
        put(c, kMargin, 296, Font::Small, "Daten veraltet · " + v.staleText, Color::Red, maxLeft);
    else
        put(c, kMargin, 296, Font::Small, v.chart.totalsText, Color::Black, maxLeft);
    drawText(c, Canvas::W - kMargin - rw, 296, Font::Small, right.c_str(), v.dataStale ? Color::Red : Color::Black);
}

void drawWarningBar(Canvas& c) {
    c.fillRect(0, 0, Canvas::W, 24, Color::Red);
    centered(c, 17, Font::BodyBold, "Panel-Akku schwach - bitte laden", Color::White);
}
}  // namespace

void renderDay(Canvas& c, const View& v) {
    c.fill(Color::White);
    int top = 0;
    if (v.warnPanelBattery) {
        drawWarningBar(c);
        top = 24;
    }
    drawBanner(c, v, top, v.warnPanelBattery);
    if (v.chart.present) {
        drawChart(c, v.chart, kPlotTop);
        drawChartFooter(c, v);
        return;
    }
    centered(c, 195, Font::Body, "noch keine Verlaufsdaten", Color::Black);
    if (v.dataStale)
        put(c, kMargin, 296, Font::Small, "Daten veraltet · " + v.staleText, Color::Red, 250);
    int w = textWidth(Font::Small, v.updatedAt.c_str());
    drawText(c, Canvas::W - kMargin - w, 296, Font::Small, v.updatedAt.c_str(), v.dataStale ? Color::Red : Color::Black);
}

void renderNight(Canvas& c, const View& v) {
    c.fill(Color::White);
    int top = 0;
    if (v.warnPanelBattery) {
        drawWarningBar(c);
        top = 24;
    }
    int bh = v.warnPanelBattery ? kCompactH : kBannerH;
    c.fillRect(0, top, Canvas::W, bh, Color::Yellow);
    c.fillRect(0, top + bh - 3, Canvas::W, 3, Color::Black);
    int mid = top + (bh - 3) / 2 - 2;  // "Gute Nacht" + cat centred (glyph metrics)
    drawText(c, kMargin, mid + 14, Font::Huge, "Gute Nacht", Color::Black, 270);
    cat::draw(c, Canvas::W - kMargin - cat::W, mid - cat::H / 2);
    if (!v.producedText.empty()) centered(c, 210, Font::Title, v.producedText.c_str(), Color::Black);
}

void renderChargeMe(Canvas& c) {
    c.fill(Color::White);
    c.rect(6, 6, Canvas::W - 12, Canvas::H - 12, Color::Red);
    c.rect(7, 7, Canvas::W - 14, Canvas::H - 14, Color::Red);
    c.rect(8, 8, Canvas::W - 16, Canvas::H - 16, Color::Red);
    centered(c, 140, Font::Huge, "Akku leer", Color::Red);
    centered(c, 190, Font::Title, "bitte laden", Color::Red);
}

void renderOff(Canvas& c) {
    c.fill(Color::White);
    c.rect(6, 6, Canvas::W - 12, Canvas::H - 12, Color::Black);
    centered(c, 130, Font::Huge, "Aus", Color::Black);
    centered(c, 180, Font::Body, "Zum Einschalten", Color::Black);
    centered(c, 202, Font::Body, "seitliche Taste unten drücken", Color::Black);
}

void renderMaintenance(Canvas& c, const MaintInfo& m) {
    c.fill(Color::White);
    c.fillRect(0, 0, Canvas::W, 30, Color::Black);
    drawText(c, kMargin, 22, Font::Title, "Wartung", Color::White);
    struct Row {
        const char* k;
        std::string v;
    };
    char bat[40];
    snprintf(bat, sizeof bat, "%d mV (%d%%)", m.batteryMv, m.batteryPct);
    Row rows[] = {{"IP", m.ip},         {"Version", m.version},  {"WLAN", m.ssid},
                  {"Update", m.updateText}, {"Akku", bat},          {"Abruf", m.lastFetch}};
    int y = 58;
    for (const Row& r : rows) {
        drawText(c, kMargin, y, Font::BodyBold, r.k, Color::Black);
        drawText(c, kMargin + 90, y, Font::Body, r.v.c_str(), Color::Black, Canvas::W - kMargin - 90 - kMargin);
        y += 30;
    }
}
