# ADR 0010: Separate frequency-band codes from channel sets

- **Status:** Accepted
- **Date:** 2026-12-13

## Context

The current catalog calls Samson Concert 288 H/I/J entries `groups`, although each code identifies a different manufacturer frequency range. Shure systems use a separate band code and group/channel compatibility plans. Other manufacturers use frequency banks, group/channel plans, direct channel presets, or tuning blocks. A single overloaded `group` field cannot accurately represent these systems.

## Decision

- Standardize `frequency_band` for the product-specific frequency variant and retain the printed manufacturer code verbatim.
- Keep VHF/UHF classification separate from the manufacturer frequency-band code.
- Model channel sets as optional and typed, preserving manufacturer terms such as compatibility group or frequency bank.
- Store each channel code and its frequency within its band and optional set.
- Represent manufacturer-defined paired A/B frequency paths on the channel option; do not confuse them with diversity antennas or independent tuner slots.
- Represent continuous tuning ranges, step size, and frequency blocks separately from preset channel sets.
- Apply regional restrictions at the narrowest scope the source supports.

## Consequences

- RF catalog schema version 1 uses frequency bands with optional channel sets.
- Saved assignments store band and optional set codes in addition to channel and paired path.
- The UI can display the exact vendor hierarchy while treating absent groups as normal.
- Compatibility groups and frequency banks retain source-specific meaning instead of being assumed interchangeable.
