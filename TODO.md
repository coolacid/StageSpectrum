# TODO

- Decide and add the application and catalog licenses before the first release; review catalog source rights and bundled dependency notices.
- Research manufacturer occupied bandwidth values and replace the provisional 200 kHz default where reliable data is available.
- Add an assignment-planning workflow that suggests the smallest changes needed to resolve conflicts while preserving compatible existing frequencies.
- Revisit the Concert 288 Band I, Channel 1, Path A screenshot observation in `docs/catalog-research-tracker.md`: measure occupied width and define “near” from controlled TX-to-SDR distance/orientation and fixed-gain tests; distinguish channel energy from broadband receiver overload.
- Research and implement intermodulation calculations and the frequency-separation rules needed for useful coordination warnings.
- Expand country restriction files beyond the initial US/Canada rules, including location-specific TV-channel availability, licensing conditions, and regulator review dates; add corresponding search entries in Settings.
- Add authoritative known-broadcaster/location data as a yellow interference source in the band plan and spectrum views.
- Review wireless-system frequency-band definitions across manufacturers and verify that overlapping ranges are represented together in shared band-plan charts.
- Complete Samson catalog coverage: verify Concert 99 regional frequency plans and government-rule applicability, visually verify the Concert 288m Group L channel 11 frequency, which is out of its published range, obtain Concert 88x/AirLine 99m/Micro Pro channel-frequency tables, and research AirLine 77/AWX, Stage 200/212/412, XPD, Go Mic Mobile, and Synth 7 variants. Do not model auto-pairing/channel-hopping systems as user-selectable channels unless the manufacturer publishes that mapping. Also complete the remaining Shure BLX, PGXD, and PSM 300 plans, and Behringer ULM202USB/ULM300USB/ULM302MIC.
- Complete the remaining ULX-D compatibility tables from the 2016 supplement for V50 and legacy/regional bands (including J51, L53, JA/AB/JB, and Z16); keep these historical frequency maps distinct from current regional band options.
- Add show-location coordinate entry, then optional city-name lookup; location-based availability and TV-station views depend on those coordinates.
- Add the headless local-network SDR service for Raspberry Pi hosts and FOH remote control.
- Review red restricted-area, yellow interference, and blue device styling in the band plan, FFT, and waterfall with users.
- Add SDR device reservation/discovery status so separate monitor windows cannot try to claim the same radio.
