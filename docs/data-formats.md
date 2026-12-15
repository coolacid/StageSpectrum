# Initial data formats

The formats below describe the current version 1 used by the planning prototype. They are still development formats and are not yet a compatibility promise.

## RF item YAML

Catalog YAML schema version 1 contains a stable `id`, manufacturer and model names, `purposes` (a list containing any of `mic`, `instrument`, and `iem`), broad `band_class`, optional occupied bandwidth in kHz, and `frequency_bands`. If the bandwidth is omitted or zero, the application uses a provisional 200 kHz default. Each frequency band has a vendor code, one or more `ranges_mhz`, and either direct `channels`, optional typed `channel_sets`, or a continuous `tuning` rule. Channels use `frequency_mhz` or a `paired_paths` mapping. Optional `channel_programming` contains verified receiver, transmitter, and sync steps plus the sync direction and source link. The Help menu displays these instructions by manufacturer and model, and prompts users to contribute when details are missing. See the [catalog model](rf-catalog-model.md).

The example is [`data/catalog/samson-concert-288.yaml`](../data/catalog/samson-concert-288.yaml). Its H/I/J values are frequency-band codes; A and B are paired paths for each channel code. The loader does not read regional-rule references from catalog entries. Instead, the app compares assignment frequencies against the selected country's regional rules.

## Regional restrictions

Country-level regulatory rules live in `data/regions/<ISO-3166-1-alpha-2>.yaml`. A file has `country_code`, `country_name`, a `coverage_note`, and a `rules` list. Each rule has a stable `id`, `label`, explanatory `note`, one or more `ranges_mhz`, and a regulator `source_url`. For example:

```yaml
country_code: CA
country_name: Canada
coverage_note: Initial nationwide rules; licensing and local availability are not fully modeled.
rules:
  - id: ca.channel-37
    label: Television channel 37
    note: Channel 37 is not available for wireless microphone operation.
    ranges_mhz:
      - [608, 614]
    source_url: https://ised-isde.canada.ca/site/spectrum-management-telecommunications/en/learn-more/key-documents/procedures/client-procedures-circulars-cpc/cpc-2-1-28-voluntary-licensing-licence-exempt-wireless-microphones-tv-bands
```

Manufacturer band plans remain in device catalogs and are checked against the selected country's rules at runtime; manufacturer-specific warnings are not copied into regional files. The initial US and Canada files include channel 37 and 600 MHz mobile-service ranges. They are intentionally incomplete: location-specific TV-channel availability, licensing, device class, power, and other conditions are not generally modeled. When an official rule has conditions the app cannot represent, state those conditions and the coverage limits in the regional file. The app's red marking is a screening result from the included data, not a complete determination of legal availability.

The selected country is stored in OS user settings. Applicable ranges appear as red overlays on the band plan, FFT, and waterfall; sweep detections remain the interference layer.

## Show SQLite file

The prototype creates two tables:

```sql
CREATE TABLE project_meta (
  key TEXT PRIMARY KEY,
  value TEXT NOT NULL
);

CREATE TABLE assignments (
  id INTEGER PRIMARY KEY,
  label TEXT NOT NULL,
  rf_item_id TEXT NOT NULL,
  manufacturer TEXT NOT NULL,
  model TEXT NOT NULL,
  frequency_band_code TEXT NOT NULL,
  channel_set_type TEXT NOT NULL,
  channel_set_code TEXT NOT NULL,
  channel_code TEXT NOT NULL,
  paired_path_code TEXT NOT NULL,
  frequency_mhz REAL NOT NULL,
  occupied_bandwidth_khz REAL NOT NULL,
  setup_confirmed INTEGER NOT NULL DEFAULT 0,
  restricted_for_country INTEGER NOT NULL DEFAULT 0
);
```

`project_meta` currently stores the show name and the advanced restricted-frequency override. The SQLite `user_version` is set to 1. The `assignments` table stores the current assignments; inventory snapshots, show dates and coordinates, mics, background RF sources, and catalog versions are not implemented. When a show is opened, preset assignments are resolved against the currently installed YAML definition by stable RF item ID, frequency-band code, optional channel-set code, channel, and paired path. Manual-frequency assignments retain their selected frequency and are checked against the current band range and step. The current conflict check only flags direct occupied-bandwidth overlap; near-channel and intermodulation checks are not implemented. Earlier prototype show files are not compatible with this initial project format. Files can be inspected with standard SQLite tools.

## Terrestrial television station snapshots

`data/tv-stations/<country>.yaml` stores a dated station snapshot. `created_date` is the file generation date. Call signs map to arrays to allow multiple transmitter records. Each record contains the station name (null if unknown), service city and province, physical RF channel, transmitter latitude and longitude in decimal degrees, and an estimated `coverage_distance_km`. Confirmed rebroadcasters include their origin call sign; absence of that marker does not establish that a station is independent.

The Canadian snapshot is generated from operational ISED TV records with channels 2–69 and valid coordinates. The importer preserves researched station names and rebroadcast details from the existing list for matching call signs, coordinates and channels. Import and calculate estimates with `python3 scripts/import_ised_tv.py temp-docs/tv`. The current application does not load or display this TV snapshot; it is retained as research data for future integration.

Distances are rough P.1546-6 field-strength screening estimates, not measured coverage or guaranteed interference boundaries. The calculation uses 41 dBµV/m, 10% time, 50% locations, a land path, rural clutter, a 10 m receiving antenna and ISED average visual ERP. It uses effective antenna height as an approximation and does not use directional patterns, terrain profiles or receiver-specific susceptibility. Missing ERP leaves the distance blank. Analog and digital ERP fields have different meanings in the ISED manual. The importer calculates estimates after installing [Py1546](https://github.com/eeveetza/Py1546), NumPy, Matplotlib and ruamel.yaml. The snapshot does not embed model metadata. For NumPy 2 the script supplies the equivalent `asmatrix` alias for Py1546's `mat` usage.
