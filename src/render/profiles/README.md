<!--
SPDX-FileCopyrightText: 2007-2010 basICColor GmbH
SPDX-License-Identifier: Zlib
-->

# Built-in CMYK profiles

Printer profiles by basICColor GmbH, released under the zlib licence (`LICENSE-ZLIB-bICC`)
as part of the "basICColor printing2009" set of the OpenICC project. They are unchanged
copies from the Debian package `icc-profiles-free` 2.4
(`icc-profiles-basiccolor-printing2009/default_profiles/printing`).

| File | Profile | Characterisation |
|---|---|---|
| `ISOcoated_v2_bas.ICC` | ISO Coated v2 (basICColor) | FOGRA39: offset, coated paper, ISO 12647-2:2004 |
| `PSO_Uncoated_ISO12647_bas.ICC` | PSO Uncoated ISO12647 (basICColor) | FOGRA47: offset, uncoated paper |

BleedBuddy builds them into the program as Qt resources (`:/bleedbuddy/profiles/`); see
`docs/adr/0003-colour-management.md`.
