# Licence choice

**Required: GPL-3.0-or-later (copyleft).** The aircraft (models, textures, sounds, systems logic) derives from the
Tu-154B-2 CE / TU-154M-CE, which is published under GPL-3.0. A derivative must stay under GPL-3.0, so the whole
repository is GPL-3.0. `LICENSE` holds the GPL-3.0 text, copied unchanged from the CE reference.

Notes for the maintainer before publishing:
1. xp154 credits: Felis (original author), the CE contributors, xp154 authors. Keep them in the README.
2. The MSFS SDK is not included; the systems exe talks to MSFS through SimConnect (a system library of the
   platform), so GPL does not pull the SDK in, and the SDK is never redistributed here.
3. New code written only for the port (native/, host/, tools/) could be dual-licensed (e.g. MIT) for reuse, but
   since it is linked with GPL-derived Lua/assets in the shipped aircraft, publishing everything as GPL-3.0 is the
   simple, safe choice.
4. Liveries show real airline marks: keep them as fan liveries (no logos used commercially) or replace before release.
