# Status

_Last updated: 2026-12-08._

## In one paragraph

The panel is installed and working: firmware **v0.3.2** (to be installed via
OTA), fed by `home-apis` **v0.3.0** on the homelab. The day screen shows:
- a solar banner with **real GoodWe data** from the SEMS+ cloud, its content
  12 px lower so the bezel doesn't shade it;
- **today's production/consumption chart** filling the rest of the screen.
  Production is the yellow area, consumption the black line, and red marks
  where the house uses more than it makes. A rough y axis ("6 kW", 4, 2) sits
  at the left edge; totals and update time are in the footer.

The calendar is no longer shown (v0.3.0). The night screen shows "Gute Nacht"
and today's production. The panel can be switched off by holding the side
Down button for 3 s.

## Versions

| Component | Version | Where |
|---|---|---|
| Firmware | v0.3.2 | GitHub release `firmware.bin`; install via maintenance + Up |
| Backend | home-apis v0.3.0 (`solar_source: sems`, `/kitchen` history) | LXC CT 110 `home-apis` on host `lab`, port 3000 |
| Old calendar proxy | icloud-calendar-api (Deno) v0.1.0 | CT 116 `calendar-api`, still serving the desk panels |

## Verified on the device (2026-11-11)

- Kitchen screen with real calendar + fake solar; night screen logic (simulator).
- Front button → maintenance screen; side Down → refresh; hold Down 3 s → "Aus" (switches off on battery) and short Down → back on.
- Setup portal `Kuechenpanel-Setup` (WiFi, backend URL, token).
- OTA via maintenance + Up (v0.1.1 → v0.1.2 → v0.1.3 → v0.1.4); LED blinks during install from v0.1.3 on.
- Battery reading 4140–4164 mV (99–100 %) on USB.

## Verified on the device (2026-11-26/27)

- Real GoodWe data in the banner (home-apis v0.2.0+).
- History chart with real data (v0.2.1 → v0.2.3 via OTA); the owner confirmed the final layout works.

## Device configuration (not in git)

Stored in NVS on the panel, entered via the setup portal: WiFi credentials,
backend URL `http://home-apis:3000` (resolves via the Internet-Box DNS to the
CT 110 address), bearer token (same as the backend's `api_token`).

## Open items

1. **Calendar cut-over (backend repo, ~2026-11-14):** compare log in CT 110 must show only the expected "Putzfrau" time difference; then move the `calendar-api` name to CT 110, stop CT 116. Desk panels then show correct times for recurring events. Steps: Obsidian homelab log `2026-11-10-home-apis-deploy`.
2. **Solar signs on real data (backend):** battery sign confirmed by the owner on 2026-12-02 (arrow matches charge/discharge). Still open: the PV/export sign once the panels produce. Fixes go in `home-apis` (`sems.go`); the firmware needs no change.
3. **Battery thresholds:** warning < 20 %, critical < 5 % are first guesses; observe a real discharge and tune.
4. **One unexplained false "Akku leer"** on the very first boot after USB flashing (later readings were 100 %). Not reproduced; if it recurs, re-measure before showing the charge screen.
5. **Minor polish:** en dash missing in the font (ASCII hyphen used); `setInsecure()` for GitHub/OTA TLS; no feedback on screen when a Down-press refresh fails.
6. **History chart, to watch:** how the red areas read once there's real production, and whether the redraw on most daytime wakes costs noticeable battery (throttle to 30 min if so, see `docs/decisions.md`).
7. **Battery share in the chart (deferred 2026-12-02, owner wants it):** mark the part of consumption covered by the home battery with **red stripes** over the consumption area (solid red stays "from the grid"). Findings so far:
   - home-apis: the history call (`statisticsAndPreV2` in `internal/solar/sems.go`) asks for `["pSystem","pConsum"]`; adding `"pBat"` and binning it like the others is ~20 lines + tests. `pBat` exists in the live flow (positive = discharge). **Not verified** that the history endpoint returns a `pBat` series: check from the home network with a throwaway `--dump-solar` build on CT 110 (`ssh lab`, `pct exec 110`).
   - Panel: the RTC copy of `/kitchen` is capped at 4000 bytes and a busy day is ~3.4 KB, so a third full series doesn't fit. Send only discharge (0 when charging/idle), ideally compact (e.g. run-length or a sparse list), and keep the 4 KB budget tested on the backend.
   - Then: parse it as an optional `bat` array in `History` (drop if malformed, like the others), add it to `ChartColumn`, draw stripes from the grid share down, extend the fingerprint.

## Recently fixed (for context)

- v0.1.1: setup portal reopened after every restart (`WiFi.SSID()` misuse).
- v0.1.2: tomorrow's events one per line, more vertical padding.
- v0.1.3: LED feedback during OTA.
- v0.1.4: hold Down 3 s to switch off.
- v0.2.0 (2026-11-26): today's production/consumption chart replaces "Morgen" on the day screen (`history` from home-apis v0.3.0). Design: `docs/superpowers/specs/2026-11-26-solar-history-chart-design.md`, plan: `docs/superpowers/plans/2026-11-26-solar-history-chart.md`.
- v0.2.1: 3 px divider above the chart (removed again in v0.2.2).
- v0.2.2: no divider; chart edge to edge directly below the calendar; totals, kW scale and update time moved to the footer.
- v0.2.3: dotted "now" line shortened to the lower 80 % of the chart.
- v0.3.0 (2026-12-02): calendar removed; chart fills the screen below the banner (160 px) with a rough y axis; banner content 12 px lower (bezel shading); night screen shows today's production.
- v0.3.1: even yellow padding above and below the banner content (banner 115 px, chart 149 px).
- v0.3.2 (2026-12-08): WiFi fast connect (cached BSSID/channel/DHCP lease, fallback to scan + DHCP), one radio start per wake. Needs a DHCP reservation for the panel on the router. Next: log battery mV and awake time per wake via `/kitchen` query params (home-apis stores them) to measure drain.
