# ADR 0004: Use documented SQLite files for inventories and show projects

- **Status:** Accepted
- **Date:** 2026-12-12

## Context

Inventories and show projects need to be portable files managed by the application. Users should also have a clear, documented way to inspect and work with those files outside the application. RF item definitions remain separate, human-editable YAML files.

## Decision

- Save each inventory and show project as a SQLite database file.
- Publish documentation for the database schema and explain how users can inspect and work with the files outside the application.
- Keep RF item catalog definitions as separate YAML files.
- Give each show project a name, date, location, and source inventory.
- When a show is created from an inventory, copy that inventory's devices and baseline channel assignments into the show, retaining the source inventory ID for reference.
- Allow users to add show-only wireless systems, such as rented or borrowed equipment, without changing the source inventory.
- Allow background RF items from the catalog to be added to a show and checked against its wireless assignments.
- For each background RF item in a show, record the actual channel or frequency range in use when known.
- For a continuously tunable wireless system, record the selected frequency in the show assignment.
- When an active background RF item's actual channel is unknown, retain its full possible range as estimated occupancy and flag the uncertainty.
- When a show is saved as a new project for a different location, keep its current assignments, recalculate location-specific conflicts and restrictions, and flag any items needing review.
- Track whether each assigned wireless channel has been set on physical equipment, and track each mic as available or in use for that show.
- Give each individual mic or transmitter a user-assigned label and optionally retain its serial number or asset tag.

## Consequences

- Each inventory and show project can be copied and backed up as a file.
- Changes to an inventory do not silently alter shows already created from it.
- The application must handle schema changes as project files evolve.
- Users can use standard SQLite tools for inspection, alongside the application UI.
