# Build MAME for Commando and Choplifter

This is a modified MAME build for the `commando` and `choplift` ROM sets. For setup and controls, see the [Commando guide](../../README-commando.md) and [Choplifter guide](../../README-choplifter.md).

## Build on Windows

In an MSYS2 **UCRT64** shell, install the build dependencies.

```bash
pacman -S --needed git make mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-python
```

From the root of the source tree, build the two-game executable.

```bash
make -j4 SUBTARGET=arcadepair SOURCEFILTER=docs/arcadepair/arcadepair.flt BUILDDIR=build-windows REGENIE=1
cp arcadepair.exe mame.exe
./mame.exe -listfull
```

Extract a Windows release before running it. The package includes the two configuration files under `cfg`, the game guides, `COPYING`, and `docs/legal`. Add your own `commando.zip` and `choplift.zip` to a `roms` directory beside `mame.exe`. For a locally built executable, the configuration files are available under `docs/arcadepair/cfg`.

The [MAME license and notices](../../COPYING) apply to this build. The source archive on the GitHub Release contains the corresponding source and build files for that release.

## Run in a browser

See the [standalone WebAssembly build guide](web/README.md) for offline
Commando and Choplifter pages.
