# Building QNeutron

Use Git, CMake 3.21+, a C++17 compiler and Qt 6.9+ with Widgets, SVG,
SerialPort and Network. If CMake cannot find Qt, set the `CMAKE_PREFIX_PATH`
environment variable to your Qt kit directory.

## Build scripts

Run the script for your platform from the repository root. Both scripts build
a Release configuration with Ninja in a directory named for the Qt version,
compiler and architecture. They read the minimum Qt and CMake versions from
the project. Set `QTDIR` to select an existing Qt kit, or
`FETCHCONTENT_SOURCE_DIR_QIEC60870` to use a local QIec60870 checkout.

| Task | Linux and macOS (Bash) | Windows x64 (PowerShell) |
|------|------------------------|--------------------------|
| Build | `./build.sh` | `.\build.ps1` |
| Build and test | `./build.sh --tests` | `.\build.ps1 -Tests` |
| Build and install | `./build.sh --install` | `.\build.ps1 -Install` |
| Custom install location | `./build.sh --install="$HOME/QNeutron"` | `.\build.ps1 -InstallPrefix "$HOME\QNeutron"` |
| Help | `./build.sh --help` | `.\build.ps1 -Help` |

Combine the test and install options to install only after all tests pass.

- **macOS** requires the Xcode Command Line Tools. The script searches
  `~/Qt` and Homebrew for Qt and uses Homebrew for missing tools.
  Installation bundles Qt in `~/Applications/QNeutron.app` and verifies
  the ad hoc signature.
- **Linux** uses distribution packages or downloads Qt with aqtinstall
  into `.build-tools` if the packaged Qt is unsuitable. The script may
  request elevated privileges to install dependencies and enable build
  repositories. System Qt builds install under `/usr/local`. Standalone
  kits default to the build directory's `install` subdirectory.
- **Windows** uses MSVC x64 and looks for Qt in `C:\Qt`. The script can
  install missing tools via winget or Chocolatey and download Qt and Ninja
  with aqtinstall. The default destination is `C:\Program Files\QNeutron`,
  which may require an elevated shell.

## Manual build

Run the following commands from the repository root.

```sh
cmake -S src -B build
cmake --build build --parallel
```

## QIec60870

By default, FetchContent tracks `main` in `build/_deps/qiec60870-src`.
Reconfigure to fetch the latest commit. To select a revision, pass
`-DQNEUTRON_QIEC60870_TAG=<tag-or-commit>` when configuring.

For offline builds, use one of the following options.

- **Local source tree.** Set `-DFETCHCONTENT_SOURCE_DIR_QIEC60870=/path/to/QIec60870`
  to the absolute path of a local checkout.
- **Installed package.** Pass `-DQNEUTRON_USE_SYSTEM_QIEC60870=ON` to use an
  installation with both IEC 101 and IEC 104 enabled. If needed, set
  `QIec60870_DIR` to the directory containing `QIec60870Config.cmake`.

## Tests

Tests are disabled by default. To enable and run them, use the following commands.

```sh
cmake -S src -B build -DQNEUTRON_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The integration test needs permission to listen on localhost. Add
`-LE integration` to the CTest command to run only offline tests.
