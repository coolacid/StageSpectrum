# RF catalog model: frequency bands, channel sets, and channels

## Model

Use **frequency band** for the manufacturer's product band code, and preserve the printed code exactly. Do not use `group` for that concept. Keep the broad VHF/UHF classification in a separate field.

Represent manufacturer tuning choices in this order:

1. **System model** — manufacturer and product model.
2. **Frequency band** — exact vendor code and one or more supported ranges.
3. **Channel plan** — the vendor's selection scheme for that band.
4. **Optional channel set** — a vendor-labeled group, bank, or other preset subset. Keep its original label and purpose.
5. **Channel** — vendor channel code and frequency.
6. **Optional paired path** — an A/B frequency where the manufacturer's plan defines paired paths for the same channel code.

The assignment key should be the stable RF item ID plus frequency-band code, optional channel-set code, channel code (or a manually selected frequency for continuously tunable systems), and optional paired-path code. A physical receiver's tuner number is deployment data, not part of the reusable catalog definition; schema v1 does not yet store it. Antenna diversity A/B is unrelated to paired frequency paths and must not be represented as a channel pair.

## Why this fits the examples

- **Samson Concert 288:** H, I, and J each label a different frequency range, so these are frequency-band codes. Within a band, the plan has channel codes 0–F and paired A/B frequencies for each code. The supplied chart does not show a separate compatibility group.
- **Shure ULX-D, QLX-D, SLX-D, Axient Digital, PSM900, and PSM1000:** the band code selects a hardware frequency variant; tables then offer channel numbers under one or more groups. Shure describes a group as a set of compatible frequencies within a band and a channel as one frequency in that group. Group labels can also carry profiles such as Full Spectrum, Robust, or Max Channels, so store the label/profile rather than treating group numbers as globally meaningful.
- **Shure BLX and PGXD:** band codes such as H8/H9 or X8/X8A are separate from groups and channel numbers in their frequency supplements. PGXD also shows region-specific band codes and disjoint ranges.
- **Audio-Technica 3000 Series:** the chart separates the product band (DE2) from the Group-Channel table. The receiver also has custom scan groups U1/U2, so manufacturer preset groups and user-created groups must remain distinguishable.
- **Sennheiser EW-D/EW-DX:** designations such as Q1-6, U1/5, and V5-7 are frequency-range variants; some have multiple disjoint ranges. Frequency sheets can list channels directly without a group. The older ew G4 menu instead uses a frequency bank and channel; Sennheiser states that factory presets within one bank are intermodulation-free.
- **Wisycom:** systems expose many groups and channels over broad tuning ranges, including user-defined frequency plans. This supports making channel sets optional and keeping tuning range separate from presets.
- **Lectrosonics:** products distinguish a broad frequency band from older 25.6 MHz frequency blocks; some systems tune in 25 or 100 kHz steps. A block is not a compatibility group or a channel number.

## Schema v1 YAML shape

This keeps channel sets optional: direct frequency/channel plans do not receive a fake group. Exact vendor terms are retained as `set_type`, `code`, and `label`.

```yaml
schema_version: 1
id: manufacturer.model
manufacturer: Manufacturer
model: Model
purposes: [mic, instrument] # any of mic, instrument, or iem
band_class: UHF # broad VHF/UHF classification
# Optional; omitted/zero uses the provisional 200 kHz application default.
frequency_bands:
  - code: G50
    ranges_mhz:
      - [470.0, 534.0]
    channel_sets:
      - set_type: compatibility_group
        code: "1"
        label: Group 1
        profile: Full Spectrum
        # Optional shared ID when the manufacturer identifies equivalent plans across bands.
        compatibility_id: shure.ulxd.full-spectrum.1
        channels:
          - code: "1"
            frequency_mhz: 470.700
          - code: "2"
            frequency_mhz: 471.175
```

For a band without vendor groups, put `channels` directly under the band. For a paired plan, a channel can instead contain:

```yaml
          - code: "0"
            paired_paths:
              A: 470.125
              B: 494.125
```

For a continuously tunable product, omit preset channels and record its tuning range, frequency step, and any disjoint ranges. Schema v1 does not support restrictions embedded in catalog entries or attached to individual bands, sets, channels, or paths. Government-sourced regional rules belong in `data/regions/`; retain manufacturer warnings in source notes and the research tracker, and do not turn them into legal restrictions without supporting government evidence.

Catalogs may also include optional `channel_programming` instructions for the product's receiver, transmitter, and synchronization procedure. These are concise, user-facing steps, with a source link and an explicit sync direction. Supported directions are `receiver_to_transmitter`, `transmitter_to_receiver`, `either`, and `automatic`. Omit unknown steps rather than guessing; the app asks users to help complete entries that have no verified instructions or are incomplete.

```yaml
channel_programming:
  receiver_steps:
    - Select a group and channel, or run the receiver's scan procedure.
  transmitter_steps:
    - Select the matching group and channel if setting up manually.
  synchronization_direction: receiver_to_transmitter
  synchronization_steps:
    - Align the IR windows and start sync from the receiver.
  source_url: https://manufacturer.example/manual
```

The continuous-tuning shape is:

```yaml
    tuning:
      mode: continuous
      step_khz: 25
```

If the manufacturer explicitly documents compatibility across separate bands, use a shared `compatibility_id` on the related channel sets. Do not infer cross-band compatibility from matching group numbers alone. The app currently checks direct occupied-bandwidth overlap between assignments; it does not calculate near-channel spacing or intermodulation products.

## Version 1

This model is the project's schema version 1. The prototype and Concert 288 sample have been migrated to it while the project is new; no compatibility with the earlier prototype shape is required. Preserve exact vendor band/group/channel codes in new definitions.

## Manufacturer references reviewed

- [Shure BLX frequency compatibility supplement](https://content-files.shure.com/Pubs/blx/blx-group-and-channel-compatibility-chart.pdf)
- [Shure PGXD frequency compatibility supplement](https://content-files.shure.com/Pubs/PGXD/PGXD_Wireless_Compatibility.pdf)
- [Shure SLX-D frequency compatibility supplement](https://content-files.shure.com/Pubs/slx/slxd-digital-freq-compatibility-addendum.pdf)
- [Shure QLX-D frequency compatibility supplement](https://content-files.shure.com/Pubs/QLX/qlxd-frequency-compatibility-chart-english.pdf)
- [Shure ULX-D frequency compatibility supplement](https://content-files.shure.com/Pubs/ULX/ULXD_Wireless_Compatibility.pdf)
- [Shure Axient Digital frequency compatibility supplement](https://content-files.shure.com/Pubs/AxientDigital/Axient_Digital_Frequency_Chart.pdf)
- [Shure PSM900 frequency supplement](https://content-files.shure.com/Pubs/psm900/psm900-fcc-us.pdf)
- [Shure PSM1000 frequency compatibility chart](https://content-files.shure.com/Pubs/psm1000/psm1000-frequency-compatibility-chart-en-us.pdf)
- [Audio-Technica 3000 Series group/channel chart](https://docs.audio-technica.com/us/0000_6407_00_3000series_scan_plans.pdf)
- [Sennheiser EW-D/EW-DX frequency-range guide](https://assets.sennheiser.com/download/assets/2026%2BSennheiser%2BEW-D%2B%26%2BEW-DX%2BDesign%2BGuide.pdf/d1539bf8e7d511f08c892a34179bc91d)
- [Sennheiser ew G4 user manual](https://docs.cloud.sennheiser.com/en-us/ew-g4/ew-g4_bedienungsanleitung_06_2025_en.pdf)
- [Wisycom MRK980 user manual](https://wisycom.com/app/uploads/2020/01/MRK980_en-u08-A4.pdf)
- [Wisycom MTP40 user manual](https://wisycom.com/app/uploads/MTP40-en-u07_A5.pdf)
- [Lectrosonics frequency coordination view](https://lectrosonics.com/wdsupport/WebHelp/freq-coord/freqcoord-view.html)
- [Lectrosonics custom-channel documentation](https://lectrosonics.com/wdsupport/WebHelp/custom-ch/custom-ch.html)

The supplied Shure Pubs file ID 259869 could not be retrieved by the available browser, so it is not included in the comparison pending identification of its model/title.
