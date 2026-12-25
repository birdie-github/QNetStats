<h1>
  <img src="https://raw.githubusercontent.com/birdie-github/QNetStats/main/dist/hicolor/32x32/apps/com.birdie-github.QNetStats.png" alt="QNetStats Icon">
  QNetStats
</h1>

---

<p>A simple network interface and statistics viewer for Linux, Windows 10/11, and macOS based on the <a href="https://knetstats.sourceforge.net/"> KDE 3 project KNetStats</a> by Hugo Parente Lima (hugo_pl).</p>
<p>QNetStats is a simple Qt network interface and statistics viewer with an associated tray icon to monitor activity.<br>It displays and graphs data transmission information for easy visualization. It also displays information such as associated IPs and MAC addresses.</p>

## Text statistics tray icons

Text icons render on demand at the pixel size requested by Qt, including
fractional display scaling, with a bounded cache for repeated size requests.
Changing the displayed rates or settings replaces the cached icon. D-Bus tray
backends receive the existing set of bitmap sizes for the panel to choose from.

Enable **Display Text Statistics** for an interface to add an icon showing upload
above download, in bytes per second. Rates use only the counter difference from
the previous sample divided by the actual elapsed time, without smoothing; the
tray tooltip uses the same rates. Until two valid samples are available, the
icon shows dashes. Short units use powers of 1024: `K`, `M`,
`G`, `T`, and `P`. **Use bits instead of bytes** is off by default; enabling
it converts rates to bits/s, uses powers of 1000 and lowercase suffixes (`k`,
`m`, `g`, `t`, `p`), and updates both the preview and tooltip units. Each monitored text icon has a unique digit from 0 to 9;
used digits cannot be selected for another monitored text icon. This limits text
icons to ten interfaces, without limiting ordinary interface monitoring.

The separate text statistics section offers all four digit corners, digit and
separate upload/download colors (red/green by default), a background color or
transparent background, a statistics font, and actual-size previews.
The font family and style are honored; its size is fitted automatically to use
as much space as possible. Both rows use the full icon width and draw their text over the
interface digit wherever they overlap. A **Show interface digit** checkbox hides the digit without releasing its
assignment. An independent **Text shadow** checkbox adds a thin contrasting
shadow around the traffic text, including when the digit is hidden. The digit stays assigned
when an interface disconnects, and the text tray icon hides until the interface
comes back up (unless flashing an unacknowledged disconnect warning). Initial
unavailable rates before two valid samples appear as dashes. Hover for
the interface name and full rates; click either icon to toggle its statistics
(on macOS, choose **Statistics** from its menu).

**Display Tray Icon** controls the original activity icon independently.
**Notify Interface Changes** controls connection notifications. With both kinds
of interface icon disabled, the application's fallback tray icon provides a
Statistics menu for monitored interfaces.

## Disconnect warnings

Enable **Flash icon on disconnect** for an interface to keep a warning visible
until acknowledged. It is off by default and independent of connection
notifications. After an observed connected interface goes down or disappears,
a warning triangle flashes for two seconds followed by one second blank. Its
tray slot stays occupied. The warning replaces the activity icon, or the text
icon if only text is enabled; with both disabled, a temporary warning icon appears.

Click the icon (or choose **Review disconnect warning** from its menu, including
on macOS) to see the detection time and current interface status. Choose
**Acknowledge** to clear it; closing the dialog keeps it pending while down.
Reconnection clears the warning immediately when detected and restores the normal
icon. Once acknowledged, an interface that remains down will not alarm again
until it reconnects and disconnects again. Disabling the option or monitoring
clears the warning; warnings are not saved across application restarts. Starting
with an interface already down does not trigger one.

### Interface history

Every tray menu offers **Interface History**, with a submenu for the interfaces
currently monitored. Each interface has a scrollable history window with a Close
button. It records Up/Down transitions independently of flashing and notification
settings, using local ISO timestamps. Down entries include the preceding uptime
as `Xd HH:MM:SS`, measured with a monotonic clock. Initial state is marked
**first observed**; the initial connected period reports **observed up for**
because the actual connection time is unknown. Disappearance counts as Down;
repeated samples of the same state do not add entries.

History retains up to 65,535 events per interface, discarding the oldest with a
notice when the limit is reached. New entries scroll into view only when already
at the bottom; reopening the window shows the latest entries. History is stored
only in memory for the duration of monitoring that interface: closing the window
retains it, while disabling monitoring or exiting discards it. No history files
are written.

Detection follows the configured sampling interval and interface state. It
cannot detect a VPN that stops passing traffic while its interface stays up,
or an interruption entirely between samples.

## Interface updates

Traffic figures update after each sample. IP addresses, netmasks, MAC addresses,
and MTU refresh only while the Statistics window is visible, at an interval of
`max(2 seconds, configured update interval)`. The first opening loads details
immediately; reopening or applying options respects the time since the last
refresh. Update intervals can be selected from 100 ms to 60 seconds.

## Smooth chart scrolling

The chart scrolls continuously at 30 frames per second by default (configurable
from 1 to 240 fps in **Preferences**), revealing new segments over one
measurement interval. Its vertical scale and maximum-speed label transition
together. Traces use crisp one-pixel strokes and move in whole device-pixel
steps to avoid antialiasing shimmer. Bounded curves round the bends while
passing through the samples without overshooting their values. This adds about
one sampling interval of visual delay without changing sampled values or the
immediate, unsmoothed tray text rates. Animation stops while the chart is hidden
and resumes from the current history when shown again.

## Compact chart mode

Double-click the traffic chart to show only the chart, its current maximum-speed
scale at the top left, and the interface name at the top right. The compact window
has no title bar or border and stays on top. Hold the left mouse button and drag
the chart to move it.

Double-click again or press Escape to restore the normal window and its previous
geometry. Resize the normal window before entering compact mode to choose the
chart size. Tray hide/show preserves the current mode; compact mode and its
position are not saved between app sessions. Window positioning and always-on-top
behavior depend on the window manager. Native dragging uses Qt 5.15 or newer;
older Qt versions use manual positioning, which may be restricted on Wayland.

## Custom icon themes

QNetStats includes six built-in tray icon themes (`Classic`, `Kppp`, `Modem`,
`Network`, `VPN`, and `Wireless`) and supports external custom themes loaded from
user and system data directories.

### Theme locations

External themes are discovered under `QNetStats/themes` inside each directory
returned by Qt's `QStandardPaths::GenericDataLocation`, in precedence order
(earlier locations take priority if the same theme name exists in more than one
place):

- **Linux**:
  - User: `$XDG_DATA_HOME/QNetStats/themes` (defaults to `~/.local/share/QNetStats/themes`)
  - System: `<dir>/QNetStats/themes` for each path in `$XDG_DATA_DIRS` (typically `/usr/local/share/QNetStats/themes` and `/usr/share/QNetStats/themes`)
- **macOS**:
  - User: `~/Library/Application Support/QNetStats/themes`
  - System / Bundle: `/Library/Application Support/QNetStats/themes` and `<AppBundle>/Contents/Resources/QNetStats/themes`
- **Windows 10 and 11**:
  - User: `%LOCALAPPDATA%\QNetStats\themes` (for example, `C:\Users\<user>\AppData\Local\QNetStats\themes`)
  - System / Application: `%PROGRAMDATA%\QNetStats\themes`, `<app_dir>\QNetStats\themes`, and `<app_dir>\data\QNetStats\themes`

### Theme structure and validation

Place each custom theme in its own subdirectory (its folder name becomes the
theme name shown in **Configure Interfaces**), containing all five status icons:

```text
MyTheme/
├── disconnected.svg   (or .png)
├── idle.svg           (or .png)
├── upload.svg         (or .png)
├── download.svg       (or .png)
└── duplex.svg         (or .png)
```

- **Formats**: Both SVG and PNG are supported. Per state, `.svg` is preferred
  over `.png` if both are present. SVGs must be valid and define a non-empty
  default size (such as `width`/`height` or `viewBox`).
- **Validation**: All five icons are validated when scanning or loading a theme.
  Themes with missing or unreadable/invalid icons are skipped with a warning.
- **Built-in name conflicts**: External themes cannot reuse a built-in theme
  name (matched case-insensitively); conflicting external themes are ignored
  with a warning.
- **Discovery & fallback**: Opening **Configure Interfaces** rescans available
  themes. If a configured theme is later removed or invalid, QNetStats falls
  back to the interface's default theme (`Wireless` or `Classic`).

## Preferences

Every tray menu provides a global **Preferences** dialog with application-wide
options:

- **Start automatically on login**: manages an XDG autostart `.desktop` entry on
  Linux (pointing to the AppImage file when running from one), a `Run` registry
  entry on Windows, or a LaunchAgent plist on macOS.
- **Systray items ordering** and **Ordering delay**: choose between
  `Automatic (system default)`, `Interfaces -> Stats`, `Stats -> Interfaces`,
  and `Grouped by interface`. Non-automatic modes re-register affected tray
  icons sequentially using the configured delay (50–999 ms, default 100 ms);
  ordering behavior depends on the system tray panel.
- **Statistics Chart**: configure the chart **History size** (10–1000 samples,
  default 50) and **Scroll framerate** (1–240 fps, default 30 fps).

## Settings

Per-interface settings store only values that differ from their defaults. Apply
or OK also removes existing default-valued entries; resetting an option to its
default removes its override. Color comparisons ignore differences in spelling
or case. The monitored-interface list is saved separately as application state.
Omitted per-interface options follow the application's defaults, including
future default changes. Global **Preferences** settings and the Statistics tab
scope selection are written explicitly to the configuration file.

## Screenshots:

![Statistics Window](https://raw.githubusercontent.com/birdie-github/QNetStats/main/.github/screenshots/qnetstats-chart.webp)
![Configure Window](https://raw.githubusercontent.com/birdie-github/QNetStats/main/.github/screenshots/qnetstats-configuration.webp)

<p>
  Preview of tray icons with different themes:
  <img align="center" src="https://raw.githubusercontent.com/birdie-github/QNetStats/main/.github/screenshots/TrayIcons.png" alt="Tray Icons Preview">
</p>

## Installation:

If you wish to install a prebuilt release, please check the <a href=https://github.com/birdie-github/QNetStats/releases>Releases page</a>. \
Otherwise, building instructions are provided below:

### Prerequisites:

An RPM SPEC file (untested) and an Arch PKGBUILD is provided within `dist/`. You can use those to install QNetStats on the appropriate distros.

QNetStats supports Qt 5.11 or newer and Qt 6 on Linux, Windows 10/11, and macOS, using Qt Widgets, Qt Network, and Qt Svg. KDE Frameworks are not required.
CMake prefers Qt6 when available and otherwise uses Qt5. The provided packaging definitions select Qt6 explicitly.

Manually building QNetStats requires Git and the following packages to be installed
 - Ubuntu: `cmake g++ qt6-base-dev qt6-svg-dev` (Qt5: `qtbase5-dev libqt5svg5-dev`)
 - Fedora: `cmake gcc-c++ qt6-qtbase-devel qt6-qtsvg-devel` (Qt5: `qt5-qtbase-devel qt5-qtsvg-devel`)
 - Arch Linux: `cmake qt6-base qt6-svg` (Qt5: `qt5-base qt5-svg`)

#### Procedure:

```bash
# Clone and enter this repository
$ git clone https://github.com/birdie-github/QNetStats && cd QNetStats
 
# Configure and build the program
$ cmake -B build
$ cmake --build build
 
# At this point, you can run QNetStats by executing the binary located at
# build/qnetstats
 
# Install the program to /usr/local (default)
$ sudo cmake --install build
```

To choose a Qt version explicitly, configure a separate build directory:

```bash
cmake -S . -B build-qt5 -DUSE_QT=5
cmake --build build-qt5

cmake -S . -B build-qt6 -DUSE_QT=6
cmake --build build-qt6
```

The default is `-DUSE_QT=AUTO`. An explicitly selected version must be installed; CMake will not fall back to another version.

### macOS

Install the Xcode Command Line Tools (`xcode-select --install`), Homebrew, and
Qt. Both Apple Silicon and Intel Macs are supported; the minimum macOS version
is determined by the installed Qt kit.

```bash
brew install cmake ninja qt
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DUSE_QT=6 \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
open build/QNetStats.app
```

For Qt5, install `qt@5`, use `-DUSE_QT=5` and
`-DCMAKE_PREFIX_PATH="$(brew --prefix qt@5)"` in a separate build directory.
To make a self-contained Qt6 bundle before copying it to `/Applications`:

```bash
cp COPYING build/QNetStats.app/Contents/Resources/LICENSE.txt
"$(brew --prefix qt)/bin/macdeployqt" build/QNetStats.app
codesign --force --deep --sign - build/QNetStats.app
```

`cmake --install build --prefix /Applications` installs the app bundle.
Deploy Qt before installing if the app must run without the build machine's Qt.
CI builds and packages an Apple Silicon (arm64) Qt6 bundle in a DMG image.
It checks bundled dependencies and signatures before packaging.
These packages are ad-hoc signed, without Developer ID signing or notarization;
Gatekeeper may require approval when opening a downloaded app.

QNetStats runs in the menu bar without a Dock icon. Click an interface icon and
choose **Statistics** to open its window; **Configure Interfaces**,
**Preferences**, **About**, and **Quit** are available from every icon. Traffic
counters use the native
`NET_RT_IFLIST2` sysctl API with 64-bit byte and packet counters, without root
privileges. Interface availability uses its native index; connection state uses
Qt's up/running flags and native media status where supported, with a flag-based
fallback for virtual interfaces. IP addresses, netmasks, MTU,
and MAC addresses use Qt Network as on the other platforms. Settings use Qt's
native preferences storage. Notification delivery depends on macOS permissions
and Qt support.

### Windows 10 and 11

Install CMake, a matching Qt 5.11+ or Qt 6 desktop kit, and its compiler. For example, use
an MSVC 2022 x64 Qt kit with Visual Studio 2022 Build Tools, the C++ workload,
and the Windows SDK. Only Qt Core, Gui, Widgets, Network, and Svg are needed.

For Qt 6, from an x64 Visual Studio developer command prompt, substituting your
Qt kit path:

```bat
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DUSE_QT=6 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64"
cmake --build build-win --config Release
"C:/Qt/6.8.3/msvc2022_64/bin/windeployqt.exe" --release --no-translations build-win/Release/qnetstats.exe
build-win\Release\qnetstats.exe
```

For Qt 5, use `-DUSE_QT=5`, point `CMAKE_PREFIX_PATH` at the Qt 5 kit, and use
that kit's compiler and `windeployqt`. The `AUTO` selection works on Windows too.

The compiler must match the Qt kit; an MSVC Qt kit cannot be used with MinGW.
`windeployqt` copies the Qt libraries and plugins needed to run the executable.
The Windows CI workflow builds an x64 Qt6 package bundling official signed Qt 6
libraries (with verified checksums and Authenticode signatures) on pushes and
pull requests to `main`, and can also be run manually. Download the
`QNetStats-Windows-x64-Qt6-<commit>` artifact from the workflow run, extract the
entire archive, and run `qnetstats.exe`. Keep the DLLs and plugin folders beside
the executable. Artifacts are retained for 14 days.

On Windows, traffic counters and connection status come from the system IP
Helper API. Adapter names shown in the UI are friendly names such as Wi-Fi or
Ethernet; settings use the internal adapter identifier. QSettings stores these
settings under `HKEY_CURRENT_USER\Software\QNetStats\QNetStats` by default.

---

## Notes / Caveats:

 - The supported platforms are Linux, Windows 10/11, and macOS.
 - Linux dummy interfaces are excluded from configuration and monitoring, including renamed dummy devices. Missing saved entries named `dummy` followed by digits are also excluded. Other virtual interfaces, including VPNs, remain available.
 - Without a system tray, a fallback window provides access to statistics, configuration, and Quit. Closing that window exits the app while no tray is available.
 - The original translations have not yet been incorporated, though the files remain in this repository

## Credits:

 - Hugo Parente Lima for the original KNetStats project that this is based on, without it this would not exist
 - [James Beddek](https://github.com/telans) for porting the app to KDE5.
 - @birdie-github for thorough testing during development, and for kindly sponsoring that work
 - All the original KNetStats contributors
 - OpenAI/ChatGPT who made this version of the application possible
