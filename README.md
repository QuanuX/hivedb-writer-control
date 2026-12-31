<div align="center">
  <a href="https://quanux.org/HiveDB"><img src="assets/hivedb-hero-terminal.svg" width="100%" alt="QuanuX HiveDB · Writer control · Coordinate a writer between batch boundaries."></a>
  <img src="assets/hivedb-pillars-matrix.svg" width="100%" alt="Authorize · Check the term · Consult the external witness → Capture · One batch · Save intent before dispatch → Control · One frame · Borrow the writer again">
  <img src="assets/hivedb-formal-specs.svg" width="100%" alt="HiveDBWriterControl · HiveDB::writer_control · CMake 3.31+   /   POSIX">
</div>

<div align="center">

# QuanuX HiveDB · Writer control

**Can a coordinator pause the next write?**

[Worked example](#worked-example) · [Install](#rolling-install) · [Build from source](#build-from-source) · [HiveDB core](https://github.com/QuanuX/HiveDB) · [Downloads](https://quanux.org/HiveDB#install)

</div>

A control connection can govern access to one writer while the data itself stays on the native append path. The application supplies the authenticated stream, exclusive assignment and independent evidence of pending work.

## Worked example

An operator asks to pause while a batch is in progress. Finish the batch and persist its receipt. Service the ready control channel before borrowing the writer again. If `active()` supplies no writer, stop dispatching. If the previous outcome is uncertain, refuse further work and reconcile the saved intent first.

[Controller API](include/hivedb/writer_control.hpp) · Dedicated authenticated stream · D02

Construction takes ownership of the connected descriptor even on failure. One `service()` call handles one frame with a two-second socket deadline. Filesystem and witness operations remain synchronous. A false result is terminal. Never keep a borrowed pointer across calls or re-enter from the authorization callback.

## Rolling install

This selection builds **HiveDBWriterControl 0.2.0** in the HiveDB rolling distribution. The RC4 bundle pairs the 0.2.0 extensions with the 0.1.0 native SDK. On Linux or macOS, provide CMake 3.31+, a C++26 toolchain and the [prerequisites below](#build-from-source).

```sh
conda create -n hivedb --override-channels -c QuanuX/label/rolling hivedb
conda activate hivedb
hive-plugins install --plugin writer_control
```

The installer includes HiveDB dependencies. Supply external development libraries separately. Use the paths printed by the installer if your prefix or release changes. To select this frozen beta in a fresh environment, use `-c QuanuX/label/beta hivedb=0.2.0rc4` in place of the rolling channel and package above.

## Build from source

This component requires HiveDBWriterRuntime 0.2.0 EXACT CONFIG, POSIX, full writer. Use `prerequisites` for the installed prefixes separated by semicolons and `prefix` for a new installation directory.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_PREFIX_PATH="$prerequisites"
cmake --build build --parallel
cmake --install build
```

Import the installed target in a project with an existing `review` executable.

```cmake
find_package(HiveDBWriterControl 0.2.0 EXACT CONFIG REQUIRED)
target_link_libraries(review PRIVATE HiveDB::writer_control)
```

Keep this prefix separate from earlier combined HiveDBPlugins installations. Use a consistent core mode and compatible toolchain across linked packages.

## Ownership and license

**Copyright © 2026 QuanuX.** QuanuX develops and maintains HiveDB and does not accept outside contributions.

QuanuX licenses this component under the [GNU Affero General Public License, version 3 only](LICENSE) (`AGPL-3.0-only`). See [NOTICE](NOTICE) for attribution.
