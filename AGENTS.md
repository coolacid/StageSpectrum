# Repository agent guidance

## Researching wireless RF catalog entries

- Use manufacturer documentation to populate the product catalog: exact model variants, band codes and frequency ranges, channel/group/bank mappings, tuning steps, and receiver/transmitter setup procedures.
- Keep manufacturer tuning data in `data/catalog/`. Preserve the manufacturer's band and channel labels and cite the source in the catalog or research tracker.
- Do not copy a manufacturer's “not for use” country or region warning into `data/regions/`. Regional files are reserved for government restrictions and must cite the relevant national regulator or official regulation.
- When a manufacturer warns against use in a country, research the government regulation that applies to the frequencies. Encode the government’s frequency ranges and conditions once in `data/regions/<ISO-3166-1-alpha-2>.yaml`; let the app compare manufacturer channel frequencies against those ranges. Do not duplicate whole manufacturer bands in regional files.
- If the government source does not establish a prohibition for a frequency or use case, do not infer one from the manufacturer warning. Record the manufacturer warning and the missing regulatory evidence in `docs/catalog-research-tracker.md` for follow-up.
- Distinguish nationwide prohibited ranges from location-dependent availability, licensed operation, device class, power, bandwidth, and service-specific conditions. Do not label a range universally prohibited when the official rule only restricts a particular use or location; document unresolved conditions and keep coverage notes in the regional file.
- Regional rule entries should include stable IDs, MHz ranges, a short explanation, and a direct official source link. Update `docs/data-formats.md` when changing the regional YAML structure.
