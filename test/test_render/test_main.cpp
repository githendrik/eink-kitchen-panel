#include <unity.h>

#include <string>
#include <vector>

#include "chart.h"
#include "render.h"

void setUp() {}
void tearDown() {}

static View dayView() {
    View v;
    v.screen = Screen::Day;
    v.pvText = "2.4 kW";
    v.houseText = "Haus 0.9 kW";
    v.gridText = "Netz → 1.1 kW";
    v.batterySoc = 78;
    v.updatedAt = "06:40";
    return v;
}

static int count(const Canvas& c, Color col) {
    int n = 0;
    for (int y = 0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++)
            if (c.get(x, y) == col) n++;
    return n;
}

// Chart over 06:00 + n bins of 5 min, all at pv/load watts, "now" at nowMin.
static ChartView chart(int n, int pv, int load, int nowMin, int scaleKw = 6) {
    ChartView c;
    c.present = true;
    c.pvW.assign(n, pv);
    c.loadW.assign(n, load);
    c.nowMin = nowMin;
    c.scaleKw = scaleKw;
    if (scaleKw == 6) c.ticksKw = {4, 2};
    c.totalsText = "Erzeugt 40 kWh · Verbraucht 12 kWh";
    return c;
}

// Column whose centre time is closest to minute m (06:00-22:00 over w columns).
static int colAt(double m, int w = 376) { return static_cast<int>((m - 360) * w / 960.0); }

void test_columns_flat_value() {
    auto cols = chartColumns(chart(120, 3000, 1000, 16 * 60), 376, 44);
    TEST_ASSERT_EQUAL(376, (int)cols.size());
    for (int x = 0; x < colAt(15 * 60); x++) {
        TEST_ASSERT_TRUE(cols[x].hasData);
        TEST_ASSERT_EQUAL(22, cols[x].pvH);
        TEST_ASSERT_EQUAL(7, cols[x].loadH);
    }
}

void test_columns_after_now_empty() {
    auto cols = chartColumns(chart(192, 3000, 1000, 12 * 60), 376, 44);
    TEST_ASSERT_TRUE(cols[colAt(11 * 60 + 50)].hasData);
    TEST_ASSERT_FALSE(cols[colAt(12 * 60 + 10)].hasData);
    TEST_ASSERT_FALSE(cols[375].hasData);
}

void test_columns_empty_history() {
    auto cols = chartColumns(chart(0, 0, 0, 6 * 60 + 3, 1), 376, 44);
    TEST_ASSERT_EQUAL(376, (int)cols.size());
    for (const ChartColumn& c : cols) TEST_ASSERT_FALSE(c.hasData);
}

void test_columns_missing_bins_have_no_data() {
    ChartView c = chart(60, 3000, 1000, 12 * 60);
    for (int i = 20; i < 23; i++) c.pvW[i] = c.loadW[i] = -1;
    auto cols = chartColumns(c, 376, 44);
    for (int i = 20; i < 23; i++) TEST_ASSERT_FALSE(cols[colAt(360 + i * 5 + 2.5)].hasData);
    TEST_ASSERT_TRUE(cols[colAt(360 + 19 * 5 + 2.5)].hasData);
    TEST_ASSERT_TRUE(cols[colAt(360 + 23 * 5 + 2.5)].hasData);
}

void test_columns_interpolate() {
    ChartView c = chart(2, 0, 0, 7 * 60, 6);
    c.pvW = {0, 6000};
    auto cols = chartColumns(c, 960, 60);  // 1 column per minute, centres at 06:00:30, 06:01:30, ...
    // bin centres at 06:02:30 (0 W) and 06:07:30 (6000 W), linear in between
    TEST_ASSERT_EQUAL(24, cols[4].pvH);  // 06:04:30 → 40 % of the way
    TEST_ASSERT_EQUAL(36, cols[5].pvH);  // 06:05:30 → 60 %
    TEST_ASSERT_EQUAL(0, cols[1].pvH);   // before the first centre: first bin
    TEST_ASSERT_EQUAL(60, cols[9].pvH);  // after the last centre: last bin
    TEST_ASSERT_FALSE(cols[10].hasData); // beyond the last bin's end
}

void test_columns_clamp_to_plot() {
    auto cols = chartColumns(chart(12, 9000, 0, 8 * 60, 6), 376, 44);
    TEST_ASSERT_EQUAL(44, cols[colAt(6 * 60 + 30)].pvH);
}

static uint8_t bufA[Canvas::kBytes];

static int countIn(const Canvas& c, Color col, int x0, int x1, int y0, int y1) {
    int n = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (c.get(x, y) == col) n++;
    return n;
}

// Without history: banner plus a short note, no calendar, no colour below.
void test_render_without_chart_placeholder() {
    Canvas c(bufA);
    renderDay(c, dayView());
    TEST_ASSERT_EQUAL(0, countIn(c, Color::Yellow, 0, 399, 104, 299));
    TEST_ASSERT_EQUAL(0, countIn(c, Color::Red, 0, 399, 104, 299));
    TEST_ASSERT_TRUE(countIn(c, Color::Black, 0, 399, 180, 200) > 100);
    TEST_ASSERT_EQUAL(0, countIn(c, Color::Black, 0, 399, 104, 170));
}

// Day view with a chart at 20:30.
static View chartDayView(int pv, int load) {
    View v = dayView();
    v.chart = chart(170, pv, load, 20 * 60 + 30);
    return v;
}

static int countBelow(const Canvas& c, Color col, int y0) {
    int n = 0;
    for (int y = y0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++)
            if (c.get(x, y) == col) n++;
    return n;
}

void test_render_chart_fill() {
    Canvas c(bufA);
    View v = chartDayView(3000, 1000);
    renderDay(c, v);
    TEST_ASSERT_EQUAL(Color::Black, c.get(12, 272));   // baseline
    TEST_ASSERT_EQUAL(Color::Yellow, c.get(100, 265)); // production fill
    TEST_ASSERT_EQUAL(0, countBelow(c, Color::Red, 104));
}

void test_render_red_where_load_exceeds_pv() {
    Canvas c(bufA);
    renderDay(c, chartDayView(1000, 3000));
    TEST_ASSERT_TRUE(countBelow(c, Color::Red, 200) > 100);
}

// The plot fills everything below the banner: top at 112, 160 px tall.
void test_render_chart_below_banner() {
    Canvas c(bufA);
    renderDay(c, chartDayView(6000, 0));  // full-scale production reaches the plot top
    for (int y = 104; y <= 111; y++)
        for (int x = 0; x < Canvas::W; x++) TEST_ASSERT_EQUAL(Color::White, c.get(x, y));
    TEST_ASSERT_EQUAL(Color::Black, c.get(200, 112));  // production outline at the top
    TEST_ASSERT_EQUAL(Color::Yellow, c.get(200, 130));
}

// Chart runs edge to edge like the banner.
void test_render_chart_full_width() {
    Canvas c(bufA);
    renderDay(c, chartDayView(3000, 1000));
    TEST_ASSERT_EQUAL(Color::Yellow, c.get(100, 265));
    TEST_ASSERT_EQUAL(Color::Black, c.get(0, 272));
    TEST_ASSERT_EQUAL(Color::Black, c.get(399, 272));
}

// "Now" line covers only the lower ~80 % of the plot (top 112, 160 px tall,
// 160 / 5 = 32 → dots start at 144).
void test_render_now_line_lower_80_percent() {
    Canvas c(bufA);
    renderDay(c, chartDayView(0, 0));  // 20:30 → column 362
    for (int y = 112; y <= 143; y++) TEST_ASSERT_EQUAL_MESSAGE(Color::White, c.get(362, y), std::to_string(y).c_str());
    int dots = 0;
    for (int y = 144; y <= 271; y++) dots += c.get(362, y) == Color::Black;
    TEST_ASSERT_TRUE(dots >= 40);
}

// Y axis: "6 kW" below the top tick, 4 and 2 on white patches at their ticks
// (4 kW → 106 px → row 166; 2 kW → 53 px → row 219).
void test_render_y_axis_labels() {
    Canvas c(bufA);
    renderDay(c, chartDayView(6000, 6000));  // fill everywhere under the labels
    TEST_ASSERT_EQUAL(Color::Black, c.get(0, 112));
    TEST_ASSERT_EQUAL(Color::Black, c.get(0, 166));
    TEST_ASSERT_EQUAL(Color::Black, c.get(0, 219));
    TEST_ASSERT_TRUE(countIn(c, Color::Black, 6, 45, 113, 124) > 20);  // "6 kW"
    TEST_ASSERT_TRUE(countIn(c, Color::Black, 6, 20, 160, 171) > 5);   // "4"
    TEST_ASSERT_TRUE(countIn(c, Color::Black, 6, 20, 213, 224) > 5);   // "2"
    TEST_ASSERT_TRUE(countIn(c, Color::White, 6, 14, 160, 171) > 20);  // patch behind "4"
    TEST_ASSERT_TRUE(countIn(c, Color::Yellow, 60, 399, 113, 230) > 1000);
}

// Hour labels end at row 281; rows 282-286 stay clear above the footer text
// (its tallest glyphs start at row 287).
void test_render_hour_labels_clear_of_footer() {
    Canvas c(bufA);
    renderDay(c, chartDayView(3000, 1000));
    for (int y = 282; y <= 286; y++)
        for (int x = 0; x < Canvas::W; x++) TEST_ASSERT_EQUAL(Color::White, c.get(x, y));
}

// Footer: totals bottom left (black), time bottom right; stale text (red)
// replaces the totals.
void test_render_chart_footer() {
    Canvas c(bufA);
    View v = chartDayView(3000, 1000);
    renderDay(c, v);
    TEST_ASSERT_TRUE(countIn(c, Color::Black, 0, 150, 288, 299) > 50);
    TEST_ASSERT_TRUE(countIn(c, Color::Black, 340, 399, 288, 299) > 30);
    TEST_ASSERT_EQUAL(0, countIn(c, Color::Black, 300, 339, 288, 299));  // no scale text any more
    v.dataStale = true;
    v.staleText = "Stand 07:15";
    renderDay(c, v);
    TEST_ASSERT_TRUE(countIn(c, Color::Red, 0, 200, 288, 299) > 50);
}

// The bezel shades the top edge: the first 12 banner rows stay plain yellow.
void test_banner_top_rows_empty() {
    Canvas c(bufA);
    renderDay(c, chartDayView(3000, 1000));
    TEST_ASSERT_EQUAL(Canvas::W * 12, countIn(c, Color::Yellow, 0, 399, 0, 11));
    TEST_ASSERT_EQUAL(Color::Black, c.get(5, 102));  // banner border at 101-103
    TEST_ASSERT_EQUAL(Color::Yellow, c.get(5, 100));
}

void test_off_screen() {
    static uint8_t buf[Canvas::kBytes];
    Canvas c(buf);
    renderOff(c);
    TEST_ASSERT_EQUAL(0, count(c, Color::Yellow));  // nothing that looks like live data
    TEST_ASSERT_EQUAL(0, count(c, Color::Red));
    TEST_ASSERT_GREATER_THAN(500, count(c, Color::Black));
}

void test_day_banner_yellow() {
    static uint8_t buf[Canvas::kBytes];
    Canvas c(buf);
    renderDay(c, dayView());
    TEST_ASSERT_EQUAL(static_cast<int>(Color::Yellow), static_cast<int>(c.get(5, 5)));
}

void test_day_panel_warning_red() {
    static uint8_t buf[Canvas::kBytes];
    Canvas c(buf);
    View v = dayView();
    v.warnPanelBattery = true;
    renderDay(c, v);
    TEST_ASSERT_EQUAL(static_cast<int>(Color::Red), static_cast<int>(c.get(5, 5)));
}

void test_night_no_yellow_pv() {
    static uint8_t buf[Canvas::kBytes];
    Canvas c(buf);
    View v = dayView();
    v.screen = Screen::Night;
    renderNight(c, v);
    // banner: y 0..103; below only the production line (none here)
    int bannerBlack = 0, bannerYellow = 0, belowYellow = 0, belowBlack = 0, catBlack = 0;
    for (int y = 0; y < Canvas::H; y++)
        for (int x = 0; x < Canvas::W; x++) {
            Color p = c.get(x, y);
            if (y < 104) {
                bannerBlack += p == Color::Black;
                bannerYellow += p == Color::Yellow;
                catBlack += p == Color::Black && x >= 320 && y < 101;
            } else {
                belowYellow += p == Color::Yellow;
                belowBlack += p == Color::Black;
            }
        }
    TEST_ASSERT_TRUE(bannerYellow > 1000);
    TEST_ASSERT_TRUE(bannerBlack > 500);   // text, cat and border
    TEST_ASSERT_TRUE(catBlack >= 50);      // cat on the right
    TEST_ASSERT_EQUAL(0, belowYellow);
    TEST_ASSERT_EQUAL(0, belowBlack);      // no calendar
    TEST_ASSERT_EQUAL(static_cast<int>(Color::Black), static_cast<int>(c.get(5, 102)));
    TEST_ASSERT_EQUAL(Canvas::W * 12, countIn(c, Color::Yellow, 0, 399, 0, 11));
}

void test_night_shows_production() {
    static uint8_t buf[Canvas::kBytes];
    Canvas c(buf);
    View v = dayView();
    v.screen = Screen::Night;
    v.producedText = "Heute erzeugt: 40 kWh";
    renderNight(c, v);
    TEST_ASSERT_TRUE(countIn(c, Color::Black, 0, 399, 185, 215) > 200);
    TEST_ASSERT_EQUAL(0, countIn(c, Color::Black, 0, 399, 104, 180));
}

void test_night_panel_warning_keeps_banner() {
    static uint8_t buf[Canvas::kBytes];
    Canvas c(buf);
    View v = dayView();
    v.warnPanelBattery = true;
    renderNight(c, v);
    TEST_ASSERT_EQUAL(static_cast<int>(Color::Red), static_cast<int>(c.get(5, 5)));
    TEST_ASSERT_EQUAL(static_cast<int>(Color::Yellow), static_cast<int>(c.get(5, 30)));
}

void test_charge_me_mostly_red_text() {
    static uint8_t buf[Canvas::kBytes];
    Canvas c(buf);
    renderChargeMe(c);
    int red = count(c, Color::Red), white = count(c, Color::White);
    TEST_ASSERT_TRUE(red > 100);
    TEST_ASSERT_EQUAL(Canvas::W * Canvas::H, red + white);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_day_banner_yellow);
    RUN_TEST(test_day_panel_warning_red);
    RUN_TEST(test_night_no_yellow_pv);
    RUN_TEST(test_night_shows_production);
    RUN_TEST(test_night_panel_warning_keeps_banner);
    RUN_TEST(test_charge_me_mostly_red_text);
    RUN_TEST(test_off_screen);
    RUN_TEST(test_columns_flat_value);
    RUN_TEST(test_columns_after_now_empty);
    RUN_TEST(test_columns_empty_history);
    RUN_TEST(test_columns_missing_bins_have_no_data);
    RUN_TEST(test_columns_interpolate);
    RUN_TEST(test_columns_clamp_to_plot);
    RUN_TEST(test_render_without_chart_placeholder);
    RUN_TEST(test_render_chart_fill);
    RUN_TEST(test_render_red_where_load_exceeds_pv);
    RUN_TEST(test_render_chart_below_banner);
    RUN_TEST(test_render_hour_labels_clear_of_footer);
    RUN_TEST(test_render_chart_full_width);
    RUN_TEST(test_render_chart_footer);
    RUN_TEST(test_render_now_line_lower_80_percent);
    RUN_TEST(test_render_y_axis_labels);
    RUN_TEST(test_banner_top_rows_empty);
    return UNITY_END();
}
