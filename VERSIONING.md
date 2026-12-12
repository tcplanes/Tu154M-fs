# Versioning

## Release candidates (now)

Tu154M-fs is released as numbered release candidates: **RC-1, RC-2, ... RC-X**. Every release gets the next number.
Only the number matters; there is no major / minor / patch meaning in it.

The project stays on RC-X numbers until it reaches a stable version, that is, until there are no more known:

- avionics and systems bugs,
- visual bugs,
- flight model bugs.

Until then, expect accelerated development: frequent releases, quick bug fixes, and changes in behaviour from one
release to the next. Please report what you find on the [issue tracker](https://github.com/tcplanes/Tu154M-fs/issues),
always with the RC number you are flying.

## Semantic versioning (later)

Once the stable state above is reached, the project switches to [semantic versioning](https://semver.org/)
(`MAJOR.MINOR.PATCH`, starting at 1.0.0). Development will then be slower, but the aircraft should be flyable and
enjoyable for everyone, and updates will be planned and less disruptive.

## Update check

The FMS compares the version of the installed package with the latest release published on GitHub and shows
UPDATE AVAILABLE after its power-up self test when a newer release exists. The installed version is read from the
package itself (`html_ui/TU154N/release.txt`), so it always matches the release you downloaded.
