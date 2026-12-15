# ADR 0005: Use separate movable windows for workspace views

- **Status:** Accepted
- **Date:** 2026-12-12

## Context

The tool needs planning, spectrum, and mic views. The FFT and waterfall should be available without making the main planning view too busy. Users may work with multiple monitors and want to place views where they prefer.

## Decision

- Provide distinct planning, spectrum, and mic views in separate movable windows.
- Let users place those windows across multiple monitors.
- Start with the spectrum view opened on demand, with a simple planning view as the default.
- When opened, center the spectrum view on the show's assigned frequencies and selected RF items, with controls to expand the displayed range.
- Show FFT and waterfall together as stacked panes with an adjustable divider.
- Allow users to click a frequency in the spectrum window to inspect it with an SDR.
- Mark restricted frequencies as labeled bands in both FFT and waterfall views, distinct from signal traces using more than color alone.
- Combine coverage from SDR devices attached to the selected host in the spectrum view, while retaining visibility of which device supplies each part.
- Automatically assign SDR devices to subranges of a requested spectrum span, with manual per-device controls.
- Use a small overlap between adjacent SDR subranges and show which device supplies each part of the spectrum.
- Remember workspace window positions and sizes, restoring any window that would be off-screen to a visible display area.
- Preserve separate, labeled device traces in overlap areas rather than treating relative readings from different devices as directly comparable.
- Show uncovered parts of a requested spectrum range as unmonitored gaps rather than filling them visually.
- Tuning to a mic automatically selects and retunes a suitable SDR, with any change in coverage clearly indicated.
- Show relative RF level by default; show calibrated absolute power only when the setup supports it.

## Consequences

- The application must support independent windows and multi-monitor placement across Linux, Windows, and macOS.
- Window positions should be managed so the workspace can be restored sensibly.
- Keep the SDR tuned to a mic selected for monitoring until the user changes the selection.
