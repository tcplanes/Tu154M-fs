# Tu-154M sound (SCSND)

WaveData sound folder (no Wwise): `project\PackageSources\SimObjects\Airplanes\TU154M_2024\common\sound\` =
`sound.xml` + 986 `t154_*.wav` (PCM 16-bit mono, 44.1/48 kHz, about 173 MB; 813 of them = crew voices, 81 MB).

## Pipeline (all offline, python = PythonHost `python.exe -B`)
1. `tools\fsb_extract.py extract\ogg` + `tools\ogg2wav.py extract\ogg extract\wav`: tu154-M `fmod\Master Bank.bank` (FSB5 Vorbis,
   55 samples incl. the M engine set out_idle/out_behind_m/starter2/out_starter_m/inn_middle/out_apu) -> wav.
2. `tools\inventory.py` -> `inventory.csv`: every `loadSample()` of the SASL modules (861 files, 759 groups).
3. `tools\snd_map.py`: the sound table (190 MSFS sounds) + SASL group -> sound map.
4. `tools\voice_map.py`: crew/checklist voice files (rus + eng from the inventory, pol like voice_pol.lua) -> index 1..813.
5. `tools\build_sound.py [--no-wav] [--no-share] [--no-voice]` -> sound.xml, wavs, `contract\sound_samples.csv`,
   `contract\voice_samples.csv`, `build\slots.csv`.
6. `tools\check_sound.py` -> gates G1-G8 + `acceptance\snd_matrix.csv`.

## How sounds are driven
- native (36): EngineSoundPresets for 3 engines (Combustion ext idle on N2, `_high`/`_behind` on N1, `_int`, JetWhine,
  Starter int/ext, NonCombustion windmill), EngineSoundTransitions (light-off, shutdown), WindSounds, GroundSounds
  (roll, touchdowns). No HOST work, needs correct `TURB ENG N1/N2:n` SimVars.
- simvar (7): cockpit airflow (AIRSPEED TRUE), rain int/windshield/ext (AMBIENT PRECIP RATE), reversers 1/3 + interior.
- shot / loop (147 L:vars): `L:T154SND_<id>` (+1 per play) / `L:T154SND_<id>_LP` (1 while playing) written by the HOST
  sound bridge = the SASL sound API (contract\requests_HOST_from_SCSND.md S7). The SASL modules keep deciding when.
- voice (813 files): 2 voice channels `L:T154VO_A` / `L:T154VO_B` = file index, see below. HOST rules: S8.

## Crew voices: design + trade-off
tu154-M plays crew callouts and the checklist reader from ONE queue (crew_voices.lua -> voice_func.read_phrase(): one
sample, then the phrase's timeout), languages rus / eng / pol (EFB setting). What the SDK (WaveData page + sound.xml
properties) allows, and what was chosen:
- a sample cannot be picked at run time: `FileName` takes one file, a comma list = RANDOM choice; no Wwise switch / RTPC
  without the Wwise editor (excluded: no Wwise). One slot per phrase is impossible (813 files, 96 slots).
- documented: a SimVarSounds `<Sound LocalVar=...>` with a `<Range>` plays when the value REACHES the range; a one-shot
  (`Continuous="false"`) plays once per entry. So each channel = one slot carrying 813 `<Sound>`s with Range idx +-0.25
  on its L:var. The ranges are disjoint, so at most one Sound of the slot is ever triggered: the safest form of slot
  sharing (unlike the 60 randomly shared prio-3 sounds, which can collide). The 2 channels alternate so a new phrase does
  not depend on the previous one having ended. Cost: 2 slots (headset 11/12) -> 2 more prio-3 sounds share; +81 MB.
- VERIFY in the sim: many Sounds on one WwiseEvent. If that fails, `--no-share` also turns the voices off; the
  alternatives then are a Wwise project (needs the editor) or a few own-slot channels for the most important callouts
  only (V1 / VR / gear / flaps).
- not possible: EFB callout volume (`voice_gain`), cutting a phrase short. Crew voices stay off in a shared cockpit
  (SASL `ismaster == 0`, as in X-Plane).
- 12 files referenced by voice_tables.lua are missing in tu154-M too (copilot flaps_*, navigator tablo): silent as there.

## Limits / VERIFY in the sim
- 96 custom WaveData slots (8 classes x 12), 2 of them = voice channels. Priorities 1-2 have their own slot; 60
  priority-3 sounds (less urgent TAWS/TCAS phrases, EFB UI, minor clicks) SHARE slots. If the sim shows two WaveData
  sounds cannot use one WwiseEvent, rebuild with `--no-share` (drops those 60, the voice channels and their contract rows).
  The TAWS/TCAS phrases could later move to the same index-channel scheme as the crew voices.
- `CustomSuffix` on extra engine layers (`_high`, `_behind`, `_int`, `_ext`): documented for presets, VERIFY with WaveData.
- SASL gain/pitch are ignored (no L:var-driven volume curves in WaveData). The loops play at their recorded level.
- One-shots cannot be stopped early (SASL stopSample on a one-shot).

## Gaps
- flap motor, hydraulic pumps: tu154-M has no samples for them (neither SASL nor FMOD bank).
- UNS-1 chime: tu154-M UNS has none (message lamp only); KAV-485 chime = `kav_chime`.
- cabin walk sound, TAWS screen game: dropped.

## 04/12 slot repack (sound.xml patched in place)

User report: an airy in-flight sound "not constant, cutting". Two loops on one WwiseEvent (air_noise + clock tick,
cockpit fan + EUP-53, DLT + inverters, PO-4500 + DLT1, APU + de-ice air, ...) play one at a time. sound.xml was
re-slotted inside each class: every loop has a WwiseEvent of its own, only one-shots share (TAWS/TCAS/flap lever
first). build_sound.py does not do this yet: re-run the repack (or teach assign_slots the rule) after a rebuild.
Backup of the old file: Documents\Tu154M_MSFS_backup_0410_comp\sound_1204.
