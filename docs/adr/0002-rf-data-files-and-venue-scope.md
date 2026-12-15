# ADR 0002: Separate RF item definitions, inventories, and show projects

- **Status:** Accepted
- **Date:** 2026-12-12

## Context

Coordination needs reusable descriptions of wireless products and other RF sources, such as television transmissions. It also needs to represent the devices a production has and their deployed channels, then assign frequencies for an individual show at a particular location. These are different kinds of data with different lifetimes. Regional coverage will start with Canada and the United States, and should be extensible by adding YAML data.

## Decision

- RF item definitions describe equipment or other RF sources and are distributed as YAML files.
- Each RF item YAML file declares its schema version so the app can validate definitions and report unsupported formats.
- Show the installed RF catalog version and last-updated date in the app and show-project details.
- The installed catalog includes both wireless system definitions and common background RF device definitions, so users can select those items without writing YAML.
- The starter background RF catalog includes general Wi-Fi and two-way radio profiles in addition to location-selected TV transmitters.
- TV RF item data describes actual transmitter sites and their frequencies, so relevant stations can be selected based on the show's coordinates.
- When a show location is set, include relevant TV transmitters automatically as background RF items, using transmitter coverage data when available and a configurable distance fallback otherwise. Let users review and hide or remove individual transmitters.
- RF item YAML definitions are maintained externally in the project's catalog location, installed with the project, and can be contributed through forks and pull requests. Supporting evidence belongs in the associated issue or pull request, not in each YAML definition.
- Shipped and user-added RF item YAML appears in one catalog location. App updates preserve user-added definitions and include updated shipped definitions.
- Catalog entries may be added or updated but are not deleted, so old equipment definitions remain available for reference. Country-specific rules live in regional YAML files; product-band exceptions are linked from catalog bands by rule ID.
- An inventory lists a production's devices and deployed channels, independent of location.
- A show project starts from an inventory and stores show-specific assignments separately, without changing the inventory's baseline assignments.
- Each show project stores manually entered location coordinates. A show can be saved as a new project for a different location.
- Canada and the United States are the initial regions. Regional data is distributed in YAML packs, users can add their own YAML data, and additional regional coverage can be added without changing the core RF item model.
- A deployed wireless system assignment uses the RF item ID, manufacturer frequency-band code, optional manufacturer channel-set code, channel code, and optional paired-path code. A physical dual receiver has independent receiver channels; each channel is represented by its own assignment.
- Show projects may include non-wireless RF items from the catalog as background sources; they are checked against wireless system assignments but do not receive channel assignments.
- Background RF catalog definitions describe available channels or frequency ranges; each show entry records the channel or range actually in use.
- If a background RF item is active but its channel is unknown, treat its full possible range as potentially occupied and mark that estimate as uncertain.
- Wireless system definitions may include manufacturer-specific channel plans with optional compatibility groups or frequency banks. These sets must not be conflated with frequency-band codes.
- Wireless system definitions may also describe continuous tunable ranges and their frequency step; a show assignment records the selected frequency for such a system.
- Bandwidth in an RF item definition means occupied RF bandwidth for overlap checking, not the SDR receiver's tuning bandwidth. A model, band, channel set, or channel may supply a default, with more specific values taking precedence.
- Frequency-separation warnings use item-specific spacing values where available and a user-configurable default otherwise.
- Invalid YAML definitions are isolated and reported; valid RF items continue to load.
- RF item data identifies VHF/UHF and exact frequency ranges. Separate country files identify jurisdiction-specific use restrictions, including options that are no longer legal to use in a region.
- A region-restricted item is visible for reference but cannot be assigned to a new show unless that show enables an override in advanced configuration.
- Restricted frequencies are clearly identified in the band plan, FFT, and waterfall displays, including when a show override is enabled.
- Spectrum views show restricted frequencies as red hatched bands, distinct from yellow interference and blue device assignments.
- Remote SDR access is limited to the venue's local network.

## Consequences

- The product needs distinct concepts and saved data for reusable RF item definitions, inventories, and show projects.
- Regional coverage should be data-driven so it can grow without changing the core RF item model.
- Users who create private RF item definitions place them alongside the other definitions; the project encourages contributing useful definitions back upstream.
- A show-specific frequency change must not silently alter the venue's baseline deployment.
- Multiple wireless system assignments of different manufacturers, models, frequency bands, channel sets, and channels may be in use at once and must be considered together during coordination.
- Missing item-specific spacing data falls back to a configurable default rather than silently suppressing near-channel warnings.
- A malformed custom YAML file does not prevent the rest of the catalog from loading.
- The Concert 288 channel plan is the first complete wireless system example for shaping the catalog model.
- Regional use restrictions must be visible when an RF item is considered for a show at a location in that jurisdiction.
- The restriction override is an explicit per-show advanced setting, not a routine assignment control.
- Restricted frequencies remain visually distinct in spectrum views even when an assignment override is active.
- Remote mode does not depend on internet access or a cloud service.
