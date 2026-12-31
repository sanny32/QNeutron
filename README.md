# QNeutron

## System requirements

- Git, CMake 3.21 or later and a C++17 compiler.
- Qt 6.9 or later with Widgets, Network, SerialPort and SVG.

## Building

Configure the project from the repository root.

```sh
cmake -S src -B build
```

| Option | Default | Description |
|--------|---------|-------------|
| `QNEUTRON_BUILD_TESTS` | `OFF` | Build the test suite. |
| `QNEUTRON_QIEC60870_TAG` | `main` | QIec60870 Git branch, tag or commit to fetch. |
| `QNEUTRON_USE_SYSTEM_QIEC60870` | `OFF` | Use an installed QIec60870 package. |

See [BUILDING.md](BUILDING.md) for offline builds and test instructions.
