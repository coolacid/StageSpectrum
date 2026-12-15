# ADR 0003: Show projects resolve current RF item definitions

- **Status:** Accepted
- **Date:** 2026-12-12

## Context

RF item YAML definitions will be edited and updated over time. A show project needs to identify the RF items it uses, while the user wants projects to use the latest definition when opened rather than preserving a frozen copy of old profile contents.

## Decision

- Show projects refer to RF items by an identity that can be matched to their YAML definitions.
- RF items have stable IDs. File hashes are not required for item matching.
- When a project is opened, it resolves each reference against the latest available definition for that RF item.
- If an update changes a frequency already assigned in a project, the latest value applies and the affected project assignment is flagged for review.

## Consequences

- Updating an RF item definition may change how an existing show project is interpreted when next opened.
- Missing or ambiguous item matches need a clear user-visible resolution path.
- RF item IDs must distinguish one definition from another even when manufacturer/model names are similar.
- Definition updates can affect how existing projects are interpreted when reopened; no frozen definition snapshot is retained.
- Projects need to surface changed assigned frequencies for review when their RF item definition is updated.
