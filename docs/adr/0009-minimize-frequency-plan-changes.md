# ADR 0009: Prefer minimal changes when suggesting show assignments

- **Status:** Accepted
- **Date:** 2026-12-13

## Context

Show projects start from an inventory's deployed channels. The planner proposes assignments but users set the frequencies on physical equipment manually. Reassigning every system can add unnecessary setup work for small productions.

## Decision

- Preserve existing inventory assignments when they are compatible at the show's location.
- Suggest the smallest set of assignment changes needed to resolve conflicts or regional restrictions.
- Assume every wireless system assignment in a show may operate at the same time, regardless of its current mic use status.
- Explain any suggested changes and leave final selection to the user.

## Consequences

- The planner optimizes for continuity with the inventory as well as compatibility.
- Mic use status is operational tracking and does not change which frequencies the planner checks for simultaneous compatibility.
- A globally different plan may have more headroom, but it is not preferred if the existing plan is already valid.
- Re-running suggestions after a show location change may flag conflicts or restrictions without silently replacing assignments.
