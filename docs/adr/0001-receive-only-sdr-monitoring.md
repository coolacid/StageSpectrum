# ADR 0001: Keep SDR operation receive-only

- **Status:** Accepted
- **Date:** 2026-12-12

## Context

The tool will use SDR hardware for spectrum monitoring and to inspect selected wireless microphone frequencies. SDR hardware can also transmit, but transmitting is outside the intended RF coordination workflow and adds operational and regulatory consequences.

## Decision

SDR support is receive-only. Selecting a microphone frequency means tuning a receiver for monitoring; the tool will not use SDR hardware to transmit.

The desktop application may view and control multiple SDR devices attached to a single SDR host, including a remote host. A local or remote SDR service manages the devices; a workspace connects to one host at a time.

The application may suggest wireless frequency assignments, but users configure the selected channels on their physical wireless equipment themselves. The application does not program wireless microphone or IEM transmitters and receivers.

The SDR service uses a common library/API layer across supported SDR types, including RTL-SDR, LimeSDR, and HackRF. Local services are supported on Linux, Windows, and macOS; a Linux service can run on a remote host such as a Raspberry Pi.

FOH can discover the remote SDR host over the venue's local network or connect by entering its address manually.

## Consequences

- SDR support focuses on receiving, tuning, spectrum display, and RF level observation.
- Remote mode allows the FOH computer to view and control the remote host's connected SDR devices.
- Multiple SDR devices on the selected host may contribute to a combined spectrum view.
- Automatically divide a requested monitoring span into subranges across connected SDRs, with manual per-device tuning controls.
- Use a small overlap between adjacent subranges to reduce coverage gaps.
- When the user tunes to a mic, select and retune a suitable SDR automatically and clearly indicate any resulting change in spectrum coverage.
- Keep the SDR tuned to the selected mic until the user selects another frequency or mic.
- RF power is shown as a relative signal meter by default; calibrated absolute readings are shown only when the SDR setup supports calibration.
- A shared SDR interface keeps hardware-specific controls behind one service API.
- Remote access remains on the local network and supports both automatic discovery and manual connection.
- Wireless equipment setup remains a manual step after the user selects or accepts a frequency plan.
- Transmit functionality would require a separate future decision and review of its operational and regulatory implications.
