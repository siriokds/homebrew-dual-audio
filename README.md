# homebrew-dual-audio

Homebrew tap for the audio modules used by
[Dual](https://github.com/siriokds/dual) as external plugins, kept in their
own repository so Dual never links against any of them directly. Each
module ships a small **plugin adapter** that wraps a library behind
`dual_audio_plugin.h` — a stable C interface Dual dlopens at runtime. For
GPL libraries (UADE, libsidplayfp) this isolation is a legal requirement;
for others (AdPlug, LGPL) it is done purely for architectural consistency
— Dual talks to `dual_audio_plugin.h` and nothing else, regardless of the
license underneath. See Dual's own `docs/CLAUDE/AUDIO_BACKEND_LICENSES.md`
for the full reasoning, and `src/audio_plugin_abi.h` in the Dual repo for
the interface itself (identical copy to each module's
`plugin/dual_audio_plugin.h` here).

One tap, one repository, multiple modules — new modules get their own
subfolder under `modules/` and their own `Formula/*.rb`, not a new
repository each.

## Modules

- **`modules/uade/`** — UADE (`mvtiaine/uade`, branch `dragnet`) built as a
  drop-in `libuade.dylib`, same public C API as stock UADE (verified
  identical `uade.h`), with additional Amiga format support: Face The
  Music, OctaMED Soundstudio/MMD3, Protracker4/Protracker IFF, MED4 (via
  conversion to MMD0), DigiBooster 3/Pro 2, ProTrekkr 1&2, NoiseTrekker 2.
  Formula: `Formula/dual-uade.rb`.

- **`modules/sidplayfp/`** — libsidplayfp (upstream, no fork — this module
  exists to isolate its GPL code from Dual's binary, not to add formats)
  built as `libsidplayfp.dylib` (ReSIDfp band-limited emulation). Formula:
  `Formula/dual-sidplayfp.rb`.

- **`modules/adplug/`** — AdLib/OPL2/OPL3 tracker and composer formats.
  AdPlug (LGPL) is built here from its main branch at a fixed commit, not
  from release 2.4 (the official `adplug` Homebrew formula): the players for
  FM-Kingtracker (`.fmk`), MusicV (`.wm`) and Miles XMIDI (`.xmi`) came after
  2.4. It is built as a static library and linked into the plugin, which
  declares exactly AdPlug's own extensions. The OPL engine is selectable
  through the `config_dialog` DSL. Formula: `Formula/dual-adplug.rb`.

- **`modules/gme/`** — console music: NES (`.nsf`, `.nsfe`), Super Nintendo
  (`.spc`), Mega Drive (`.gym`), Game Boy (`.gbs`), PC Engine (`.hes`), MSX
  (`.kss`), ZX Spectrum and Amstrad (`.ay`). Built against the official
  `game-music-emu` Homebrew formula (Game_Music_Emu, LGPL). The adapter
  unpacks packed GYM files, which the library refuses, and starts HES and
  KSS files from their first track that sounds. Formula: `Formula/dual-gme.rb`.

- **`modules/openmpt/`** — PC tracker formats (MOD, S3M, XM, IT, and more).
  Same shape as `modules/adplug/`: BSD-3-Clause, no isolation required,
  built purely for architectural consistency against the official
  `libopenmpt` Homebrew formula. Formula: `Formula/dual-openmpt.rb`.

- **`modules/stsound/`** — Atari ST YM2149 chiptune (`.ym`). MIT, again no
  isolation required. Unlike every other module the source is **vendored
  directly** (not a submodule): upstream `arnaud-carre/StSound` has been
  unmaintained for years, and StSound was never distributed as a library
  anyway — it is meant to be compiled into whatever uses it. The formula
  compiles source + adapter into one self-contained dylib, no dependencies
  beyond libc++. Formula: `Formula/dual-stsound.rb`.

## Installing

```sh
brew tap siriokds/dual-audio
brew trust siriokds/dual-audio --tap
brew install siriokds/dual-audio/dual-uade
brew install siriokds/dual-audio/dual-sidplayfp
brew install siriokds/dual-audio/dual-adplug
brew install siriokds/dual-audio/dual-openmpt
brew install siriokds/dual-audio/dual-stsound
brew install siriokds/dual-audio/dual-gme
```

## Step by step

**1. `brew tap siriokds/dual-audio`**
Clones this repository into Homebrew's own tap directory and registers it
so `brew` knows the formulae under `Formula/` exist under the
`siriokds/dual-audio` namespace. Nothing is built yet. No URL needed:
`brew tap user/name` defaults to `https://github.com/user/homebrew-name`,
and this repository's name already follows that convention.

**2. `brew trust siriokds/dual-audio --tap`**
Homebrew refuses to run formula code from a tap it doesn't already know
until you explicitly confirm it — required for any third-party tap, not
specific to this one. The confirmation is stored locally
(`~/.homebrew/trust.json` or under `$XDG_CONFIG_HOME`), keyed by tap name:
it's a one-time thing **per machine** (verified that uninstalling and
untapping does not clear it), not per install.

**3. `brew install siriokds/dual-audio/<formula>`**
Runs one formula specifically — install only the modules you need. Each
one downloads its own upstream source plus small build-time dependencies,
builds the library, then compiles this repo's own plugin adapter against
it and installs both.

## Where things end up, and why `keg_only`

Each formula here is `keg_only`: Homebrew does **not** create its usual
symlinks into `/opt/homebrew/lib`, `/opt/homebrew/include`, etc. — every
module keeps its library AND its plugin adapter under its own
`/opt/homebrew/opt/dual-<name>/lib/`, which is exactly the convention
Dual's own loader scans (`audio_plugin_loader.cpp`: any
`/opt/homebrew/opt/dual-*/lib/*.dylib` exposing the right symbol gets
picked up automatically, no path to configure). For `dual-uade`
specifically this also avoids clashing with the official `uade` formula,
which installs a stock `libuade.dylib` under those same shared names.

```sh
/opt/homebrew/opt/dual-uade/lib/libuade.dylib
/opt/homebrew/opt/dual-uade/lib/libdual_uade_plugin.dylib   # what Dual actually loads
/opt/homebrew/opt/dual-uade/include/uade/uade.h
/opt/homebrew/opt/dual-uade/bin/uade123                     # standalone CLI player, useful for a quick test

/opt/homebrew/opt/dual-sidplayfp/lib/libsidplayfp.dylib
/opt/homebrew/opt/dual-sidplayfp/lib/libdual_sidplayfp_plugin.dylib
```

## Verifying `dual-uade` actually built the fork (not stock UADE)

Stock UADE doesn't support Face The Music; this fork does:

```sh
grep -c FaceTheMusic /opt/homebrew/opt/dual-uade/share/uade/eagleplayer.conf
# → 1 if this is really the fork; 0 would mean something went wrong
```

## Building a module manually, without Homebrew

Each module also has its own build script, for the same result without
going through `brew` (produces the library only, not the plugin adapter —
that one is only wired up in the Formula today):

```sh
git submodule update --init --recursive
modules/uade/build-macos.sh
modules/sidplayfp/build-macos.sh
```

Produces `modules/<name>/build/macos/lib/lib*.dylib` and the matching
headers. Override the install location with `PREFIX=/some/path`.

## Uninstalling / re-tapping

```sh
brew uninstall dual-uade dual-sidplayfp
brew untap siriokds/dual-audio
```

`brew untap` refuses to run while a formula from the tap is still
installed — uninstall it first.

## License

**GNU General Public License v2.0** — see [LICENSE](LICENSE). The UADE
core (`modules/uade/src/`) is GPL-2.0-only, libsidplayfp
(`modules/sidplayfp/src/`) is GPL-2.0-or-later; this repository,
distributing them, is licensed the same way as a whole. The `Formula/*.rb`
recipes themselves would not individually require GPL (they contain no
module code, only build instructions — the same reasoning Homebrew's own
`homebrew-core` uses to stay BSD-2-Clause despite hosting formulae for GPL
software), but are covered by the same repository-wide license for
simplicity.

See `modules/uade/src/COPYING`, `COPYING.GPL` and `COPYING.LGPL` for
UADE's own upstream licensing notes (parts of `amigasrc/score/` are LGPL;
`players/` contains per-file licenses and copyright holders — read before
reusing an individual player outside this build). See
`modules/sidplayfp/src/COPYING` for libsidplayfp's own notice.
