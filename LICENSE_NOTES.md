# Licence choice

**Required: GPL-3.0-or-later (copyleft).** The aircraft (models, textures, sounds, systems logic) derives from the
Tu-154B-2 CE / TU-154M-CE, which is published under GPL-3.0. A derivative must stay under GPL-3.0, so the whole
repository is GPL-3.0. `LICENSE` holds the GPL-3.0 text, copied unchanged from the CE reference.

## Credits
Felis (original author of the Tu-154 for X-Plane) and the Tu-154B2-CE / TU-154M-CE contributors; see `NOTICE.md`.

## Not included
The Microsoft Flight Simulator SDK is not part of this repository or of the packages. The systems module uses the
simulator's platform interfaces (System Libraries in the sense of GPL-3.0 section 1); install the SDK to build.
No commercial navigation database (AIRAC) is included; the FMS reads the simulator's own database. The RSBN station
list (`rsbn.dat`) and the magnetic variation table (`mag_dec.dat`) come unchanged from the GPL upstream aircraft.

## Third-party content with its own licence
- Fonts: see `LICENSES/` (SIL OFL 1.1, Apache-2.0, DejaVu licence, CC BY-ND 4.0 for MS33558C, used unmodified;
  the TTF copy is a format conversion, allowed by CC BY-ND 4.0 section 2(a)(4)).
- EFB photo wallpapers: Wikimedia Commons images under CC BY / CC BY-SA, resized and cropped; authors and licences in
  `efb_win/wallpapers/CREDITS.txt`.
- Polish crew voice lines (`t154_v_crew_pol_*.wav`): synthesised with Piper (MIT) and the pl_PL voices gosia and
  darkman (dataset: OHF-Voice voice-datasets, CC0) and mc_speech (dataset: The MC Speech Dataset, stated as CC0 on the
  voice model card).

## Trademarks
Tupolev, airline names and registrations, Microsoft Flight Simulator, SimBrief, Navigraph, ChartFox and other names
belong to their owners and are used only to describe the aircraft and what it works with. This project is not
affiliated with or endorsed by any of them. Only a blank livery is included.
