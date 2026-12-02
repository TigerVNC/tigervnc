# macOS fork notes

## Building the viewer

TigerVNC needs FLTK **1.3** (1.4 fails the CMake version check).
`fltk@1.3` is keg-only, so point CMake at it instead of linking it.

```sh
brew install cmake fltk@1.3 pixman gnutls nettle gettext jpeg-turbo
# if plain `fltk` (1.4) is installed it may be picked up first: brew uninstall fltk
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_VIEWER=ON \
      -DCMAKE_PREFIX_PATH="$(brew --prefix fltk@1.3);/opt/homebrew"
make -C build -j vncviewer          # binary: build/vncviewer/vncviewer
make -C build dmg                   # optional: app bundle / disk image
```

## Fork changes

- **Native full screen** (`MacNativeFullScreen`, default on): full screen on a
  single monitor uses macOS native full screen, so the session gets its own
  Space (three-finger swipe / Ctrl+arrow between it and other desktops; the
  green button works too). `FullScreenMode=All/Selected` spanning several
  monitors still uses FLTK's borderless full screen, since a native full-screen
  window cannot span monitors. Use `-MacNativeFullScreen=0` for upstream behaviour.
- **Double-click sessions**: the app registers `.tigervnc` files (the format
  written by "Save as..."). Opening one from Finder/Dock connects straight away,
  each session in its own process.
- **Saved sessions list** in the connect dialog: "Save session..." stores the
  current server and options as `~/.config/tigervnc/sessions/<name>.tigervnc`;
  click a session to load it, double-click (or Enter) to connect, "Delete" to
  remove it. These are ordinary `.tigervnc` files, so they also double-click.

File associations only apply to a bundled app: `make -C build dmg`, then copy
`TigerVNC.app` to /Applications.
- **Saved credentials**: on macOS the login dialog's checkbox is "Save password
  in Keychain". Username and password are stored per server in the login
  keychain (`TigerVNC: host::port`, visible in Keychain Access) and used
  automatically next time. Credentials the server rejects are deleted, so you
  are asked again instead of failing in a loop.
