# ADR 0007: Provisional code and RF catalog licenses

- **Status:** Provisional; review before the first release
- **Date:** 2026-12-13

## Context

The project should be open source and encourage companies and other users to share improvements. The RF catalog is data with provenance that may differ from the application code, so the two need separate licensing decisions.

## Decision

- Provisionally license application code under AGPL-3.0-or-later.
- Provisionally license project-authored RF catalog data under CC BY-SA 4.0, provided the project has the rights to apply that license to the data.
- Revisit both decisions before publishing a release or accepting catalog contributions. These proposals are not final licenses, and no license files have been added yet.

These licenses encourage reciprocal sharing in specified cases but do not require a contributor to submit changes as a pull request to the upstream project.

## Consequences

- Code and catalog data carry separate license notices.
- Catalog contributions need source and rights review before inclusion.
- The repository must make the license scope and the provisional status clear until the publication review is complete.
