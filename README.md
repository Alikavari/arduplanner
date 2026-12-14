# ArduPlanner — Qt

ArduPlanner is an experimental, native Linux ground control station (GCS) for ArduPilot, built with C++20, Qt 6 and QML. It provides a Mission Planner–inspired desktop interface without requiring Wine, Mono or Python.

**Current version:** 0.1.0

> [!WARNING]
> ArduPlanner is experimental and is not flight-ready. Start with SITL or a disarmed flight controller with its propellers removed. Use a trusted local MAVLink connection; MAVLink signing and authentication are not implemented.

## 1. Prerequisites

The instructions below target **Ubuntu 24.04 LTS** (desktop). Other Linux distributions with compatible dependencies may also work.

- C++20-compatible compiler (GCC or Clang)
- CMake 3.21 or newer
- Qt 6.4 or newer, including Qt Quick, Quick Controls, Serial Port and Network
- Git and standard Linux build tools
- A graphical desktop session (X11 or Wayland)

Install the required build tools, Qt development libraries and QML runtime modules:

```bash
sudo apt update
sudo apt install -y \
    git build-essential cmake ninja-build \
    qt6-base-dev qt6-declarative-dev libqt6serialport6-dev \
    qml6-module-qtquick \
    qml6-module-qtquick-controls \
    qml6-module-qtquick-layouts \
    qml6-module-qtquick-window \
    qml6-module-qtquick-templates \
    qml6-module-qtqml-workerscript \
    qml6-module-qtquick-dialogs
```

Optional packages for running all JavaScript tests and extracting ZIP archives:

```bash
sudo apt install -y nodejs unzip
```

Python and Node.js are not required to run the application.

## 2. Download the source code

On the GitHub repository page, select **Code → HTTPS** and copy the repository URL. Clone the repository, replacing `REPOSITORY_URL` with that URL:

```bash
git clone REPOSITORY_URL arduplanner
cd arduplanner
```

Alternatively, select **Code → Download ZIP**, extract the archive and open a terminal in the extracted project directory (the directory containing `CMakeLists.txt` and `run.sh`).

## 3. Build and run

From the project root:

```bash
chmod +x run.sh
./run.sh
```

The script automatically configures CMake, builds a Release version in `build/` and launches ArduPlanner. The first build may take several minutes. Subsequent launches reuse the existing build directory and rebuild changed files.

Once built, you can launch the executable directly:

```bash
./build/arduplanner
```

Do not run ArduPlanner with `sudo`.

### Manual build (optional)

If you prefer to configure and compile the application manually:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4
./build/arduplanner
```

Adjust the parallel job count to suit your available memory and CPU. No system-wide installation is required.

### MAVLink dependencies

The supplied source includes generated MAVLink C headers in `third_party/mavlink`, so no separate MAVLink installation is normally required.

If the headers are missing, CMake automatically downloads them from [mavlink/c_library_v2](https://github.com/mavlink/c_library_v2). This fallback requires access to GitHub and uses the unpinned `master` branch.

For an offline build, point the launcher to an existing copy of the generated headers:

```bash
MAVLINK_INCLUDE_DIR=/absolute/path/to/c_library_v2 ./run.sh
```

The selected directory must contain `ardupilotmega/mavlink.h`.

## 4. Serial / USB permissions

For USB flight controllers and serial telemetry radios, grant your Linux account access to serial devices:

```bash
sudo usermod -aG dialout "$USER"
```

Log out of Ubuntu and log back in before connecting. Verify your group membership with:

```bash
groups
```

Connect the flight controller and check for available serial devices:

```bash
ls /dev/ttyACM* /dev/ttyUSB* 2>/dev/null
```

Typical devices are `/dev/ttyACM0` and `/dev/ttyUSB0`.

## 5. Launch options

| Command | Description |
| --- | --- |
| `./run.sh` | Build and launch normally. |
| `./run.sh --no-auto-connect` | Suppress automatic connection discovery at startup. |
| `./run.sh --offline-map` | Start with online map requests disabled. |
| `./run.sh --no-auto-connect --offline-map` | Start without automatic discovery or online map requests. |
| `BUILD_DIR=build-alt ./run.sh` | Use a separate build directory. |
| `QT_ROOT=/path/to/Qt/6.x/gcc_64 ./run.sh` | Build with an alternative Qt SDK. |

The offline-map option disables online tile requests at startup; it does not download offline maps.

## 6. Basic connection options

Open the application's connection dialog and select the appropriate transport.

| Transport | Typical settings |
| --- | --- |
| Serial / USB | `/dev/ttyACM0`, 115200 baud for USB; use the configured baud rate for a telemetry radio (often 57600). |
| UDP listener | Local port `14550`. |
| TCP client | Host `127.0.0.1`, port `5760`, if a server is listening there. |

The connection indicator becomes active only after a valid ArduPilot heartbeat is received. Automatic discovery is enabled by default unless disabled in the application's preferences or at startup.

## 7. Run tests

After building, run the complete available CTest suite:

```bash
ctest --test-dir build --output-on-failure
```

Node.js must be installed before CMake configuration for the optional JavaScript tests to be registered.

To check that the GUI starts without a physical flight controller or desktop window:

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./build/arduplanner --smoke-test
```

## 8. Troubleshooting

| Problem | Solution |
| --- | --- |
| CMake cannot find Qt6 | Install the Qt development packages in section 1, or specify `QT_ROOT` for a separate Qt SDK. |
| QML module is not installed | Install all listed `qml6-module-*` packages. Development libraries alone are not sufficient. |
| `Permission denied` on a serial device | Add your account to `dialout`, then log out and back in. |
| No serial device appears | Check the USB data cable, reconnect the device and scan again. |
| Port is busy | Close other serial/telemetry applications using the same device. |
| Build fails due to insufficient memory | Use the manual build commands with `--parallel 2` or `--parallel 1`. |
| Stale CMake cache or incompatible build directory | Run `BUILD_DIR=build-fresh ./run.sh` to configure a fresh build without deleting existing files. |
| OpenGL or graphics rendering errors | Try `QT_QUICK_BACKEND=software ./run.sh`. |
| Map tiles do not load | Check internet access and provider availability, or start with `--offline-map`. |
| GitHub cannot be reached during configuration | Use the bundled MAVLink headers or set `MAVLINK_INCLUDE_DIR` as described above. |

## Further documentation

- [MAVFTP documentation](MAVFTP.md)
- [Optional flight-controller Lua bridge](fc_scripts/README.md)
- [ArduPilot documentation](https://ardupilot.org/)
- [MAVLink documentation](https://mavlink.io/en/)
- [Qt documentation](https://doc.qt.io/qt-6/)

## Contributing

Bug reports and pull requests are welcome. Include your Ubuntu version, Qt version, relevant error messages and steps to reproduce the issue when reporting a problem. Review and test changes in SITL or on a safe bench setup before using real hardware.
