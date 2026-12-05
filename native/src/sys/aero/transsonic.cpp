// Tu-154M native: xp154 Custom Module/transsonic.lua - NOT RUN in xp154.
// xp154 modules/main.lua:146 has `-- transsonic {}` ("2026-11-13: off, the reference M has no per-element Cl/Cd/Cm
// additions (file kept)"). Its only outputs are X-Plane flight-model element arrays
// (sim/flightmodel2/wing/elements/element_c{l,d,m}_addition[...]) that have no MSFS equivalent. Same behaviour as
// xp154 = nothing runs, so no system is registered. If it is ever re-enabled in xp154, port it here (order 31..89
// slot after flap_aero per its main.lua position).
