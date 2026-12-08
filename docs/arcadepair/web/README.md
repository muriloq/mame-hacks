# Standalone browser builds

Install Git, GNU Make, Python 3, a host C/C++ toolchain, and the Emscripten SDK.
Activate Emscripten 7.0.1, then run one or both commands from the MAME source
directory.

```sh
docs/arcadepair/web/build.sh commando
docs/arcadepair/web/build.sh choplifter
```

The first build downloads the Emscripten SDL3 ports. Each HTML file embeds the
JavaScript loader and compressed WebAssembly binary. Open `commando-web.html`
or `choplifter-web.html` directly in a modern browser and select your local
`commando.zip` or `choplift.zip`. The page reads the ROM locally and works offline.

Commando offers independent Dual Stick, Air Support, and More Bullets options.
The arrow keys move, WASD aims and fires with Dual Stick, Z fires or confirms
initials, X throws a grenade, and C calls air support.

Choplifter offers 4:3, 16:9, and 21:9 screen formats and optional Side-Fire Turbo.
The arrow keys move, Z fires, and X turns.

In either game, 5 adds a credit, 1 starts, and Tab opens the MAME menu.
Reloading clears the current session. See [COPYING](../../../COPYING) for
MAME's licensing and notices.
