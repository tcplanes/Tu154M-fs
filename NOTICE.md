# Notice: modified version

**Tu154M-fs is a modified version** of the Tu-154M for X-Plane by **Felis**, as continued by the community
(Tu-154B2-CE, TU-154M-CE). It is **not** an official release by Felis or by the CE teams, and they do not
support it. Report problems with this port to the Tu154M-fs project, not to them.

Upstream works this is based on (GPL-3.0):
- Tu-154M / Tu-154B-2 for X-Plane: Felis (original author); Ivan; Evgeny (X-Plane 12 restoration); Ilya and Niko (TU-154M-CE).
- Tu-154B2-CE (Silver and contributors): https://github.com/Unicode4all/Tu-154B2-CE
- TU-154M-CE: https://github.com/LincolnCFCruz/TU-154M-CE
- KLN 90B GPS: todirbg, https://github.com/todirbg/kln90b

What the Tu154M-fs contributors changed (2026), in short:
- Converted the X-Plane aircraft to Microsoft Flight Simulator 2024: exterior and cockpit models (OBJ -> glTF,
  `ext/tools`, `ckpt/tools`, post-passes in `tools/*.js`), textures, sounds, flight model and configuration files.
- Rewrote the aircraft systems (SASL / XTLua Lua) in C++ (`native/`), running inside the simulator as a wasm
  module, plus an EFB and a toolbar panel. (Up to RC-26 they also ran as the external `Tu154M_Systems.exe`;
  that code is in the git tag `last-standalone-exe`.)
- Reworked cockpit parts (UNS-1, MFD-640, KAV-485, engineer panel), and replaced
  non-free fonts with free or own fonts (`native/tools/gen_free_fonts.js`).
- Dated changes: see the git history of this repository and the release notes.

This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
version. It is distributed WITHOUT ANY WARRANTY; see `LICENSE`.
