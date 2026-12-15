# ADR 0008: Use C++, Qt Widgets, and SoapySDR as the starting stack

- **Status:** Accepted
- **Date:** 2026-12-13

## Context

The application needs a cross-platform desktop interface with multiple movable windows, a local or remote SDR service, and a shared hardware interface for RTL-SDR, LimeSDR, HackRF, and additional SDR types. The service and interface need a common implementation language, and the license terms of the Qt modules and SDR drivers must work with the project's provisional AGPL license.

## Decision

- Use C++ for the application and SDR service.
- Use Qt Widgets for the Linux, Windows, and macOS desktop interface.
- Use SoapySDR as the hardware-facing SDR API, behind the project's local/remote service boundary.
- Target RTL-SDR, LimeSDR, and HackRF support in the first SDR-capable release.
- Bundle SoapySDR and supported device modules with desktop installers where practical.
- Review the exact Qt modules, SoapySDR modules, hardware libraries, and bundled dependencies before publishing releases.

## Consequences

- The desktop app and SDR service can share native C++ APIs and data types.
- Hardware-specific support remains in SoapySDR device modules.
- Release packaging must include the required license notices and satisfy the terms of every bundled component.
- Cross-platform packaging and driver availability remain separate validation tasks for Linux, Windows, macOS, and Raspberry Pi Linux.
