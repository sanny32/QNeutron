# Building QNeutron

Use Git, CMake 3.21+, a C++17 compiler and Qt 6.9+ with Widgets, SVG,
SerialPort and Network. If CMake cannot find Qt, set the `CMAKE_PREFIX_PATH`
environment variable to your Qt kit directory.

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
