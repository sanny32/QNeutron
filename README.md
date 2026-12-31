# QNeutron

## System requirements

- Git, CMake 3.21 or later and a C++17 compiler.
- Qt 6.9 or later with Widgets, Network, SerialPort and SVG.

## Building

The build scripts prepare dependencies and build QNeutron in Release mode
with Ninja. Run one of the following commands from the repository root.

```powershell
# Windows (PowerShell)
.\build.ps1
.\build.ps1 -Tests
.\build.ps1 -InstallPrefix "D:\Apps\QNeutron"
```

```sh
# Linux and macOS (Bash)
./build.sh
./build.sh --tests
./build.sh --install="$HOME/.local"
```

Use `-Help` (PowerShell) or `--help` (Bash) to list all options.
See [BUILDING.md](BUILDING.md) for dependency installation, offline builds,
testing and installation paths.

### Manual CMake build

Run these commands from the repository root. Replace `/path/to/Qt/6.9/<kit>`
with the path to your Qt kit.

```sh
cmake -S src -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.9/<kit> -DQNEUTRON_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Options:

| Option | Default | Description |
|--------|---------|-------------|
| `QNEUTRON_BUILD_TESTS` | `OFF` | Build the test suite. |
| `QNEUTRON_QIEC60870_TAG` | `main` | QIec60870 Git branch, tag or commit to fetch. |
| `QNEUTRON_USE_SYSTEM_QIEC60870` | `OFF` | Use an installed QIec60870 package. |
