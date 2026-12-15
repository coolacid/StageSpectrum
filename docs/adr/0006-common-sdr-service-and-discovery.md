# ADR 0006: Use a shared SDR service interface with LAN discovery

- **Status:** Accepted
- **Date:** 2026-12-12

## Context

The tool should work with RTL-SDR, LimeSDR, HackRF, and multiple devices of the supported types attached to one host. Users need local SDR access on Linux, Windows, and macOS, and remote access from FOH to a stage-side host such as a Raspberry Pi.

## Decision

- Use a shared library/API layer to present supported SDR hardware through one common interface.
- Run the SDR service locally on Linux, Windows, or macOS, or on a remote Linux host.
- Bundle the SDR runtime and supported device modules with the desktop installers where practical.
- Provide a separate headless Raspberry Pi service installer, with an option to start the service automatically at boot.
- Discover remote SDR hosts automatically over the venue LAN, with manual address entry as a fallback.
- Require a one-time pairing step before the desktop app can control a newly discovered SDR host.
- A workspace connects to one SDR host at a time; that host may have multiple SDR devices attached.

## Consequences

- Hardware-specific behavior is handled behind the shared SDR interface.
- The service must support the relevant OS and processor architectures for desktop computers and Raspberry Pi hosts.
- Installer packages must preserve component license notices and fulfill the license terms for all bundled SDR modules and their dependencies.
- Network discovery and manual connection both need clear status and connection feedback.
- Pairing must establish control access without requiring an internet account or cloud service.
