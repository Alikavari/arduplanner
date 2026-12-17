# ArduPlanner Qt — MAVFTP

MAVFTP is included in ArduPlanner v0.1.0. No additional packages beyond the existing Qt 6.4+ Quick, QuickControls2, SerialPort, Network, and MAVLink C library are required. Start from the project directory with `./run.sh`.

## File manager
Open DATA → SD Card / MAVFTP, or CONFIG → MAVFTP. The left pane lists a local folder (Downloads by default); the right pane lists the selected autopilot's filesystem. Enter a path or double-click a folder, use Up/Refresh, filter or sort by name/size. Select multiple rows using Ctrl or Shift. Transfer with buttons, context menu, internal drag/drop or Ctrl+C then Ctrl+V in the opposite pane. Ctrl+A selects visible rows, F5 refreshes, F2 renames a remote entry, Delete opens a confirmation dialog. Remote mkdir, rename, nonrecursive delete and batch file transfer are supported. After mutations, the remote directory is re-listed. No Arm or mode commands are added.

## Protocol
`MavFtp` is an asynchronous, single-session client of MAVLink `FILE_TRANSFER_PROTOCOL` (ArduPilot target component). It uses the official 12-byte FTP header, little-endian fields, directory-entry pagination, ACK/NAK, stable request sequence on timeout, and bounded retries. Downloads stream into QSaveFile, use BurstReadFile initially, fall back to ReadFile from the first missing contiguous offset on loss/timeout/unsupported burst, require EOF and at least the advertised file length before committing. Uploads use a uniquely named `.ap-upload-*.part` on the remote device; after closing, compare the remote CalcFileCRC32 with local MAVLink CRC32 (initial zero/no final XOR), then rename. Remote operations are disabled while armed. Existing names in the current listing and existing local destination files are refused; do not modify the same directory from another client concurrently (FTP rename and local file commit do not offer atomic no-replace semantics).

A failed/cancelled upload may leave a temporary remote file; its path is reported if known. Delete manually after refresh. A disconnected transfer discards the incomplete local file. Reset FTP is an explicit recovery action that can close other clients' FTP sessions. Use only if required. Do not download a growing active log if you need a stable snapshot; close the log first. Remote files use 32-bit offsets, so files larger than approximately 4 GiB are not supported. Folder transfer is not recursive; folders are navigable and empty remote folders can be removed. Upload CRC support is required; unsupported CRC results in a failed upload with a temporary file left for inspection. Download integrity uses contiguous offsets, advertised size and EOF, not a second remote CRC read. No resume across disconnect, external desktop drag/drop, remote-to-remote copy, cut/move, or timestamp listing in this release.

## Tests
`ctest --test-dir build --output-on-failure` includes `mavftp_protocol` (mock FTP server: listing offset, burst gap, retry, CRC-verified upload, armed write guard and disconnect cleanup) and `ftp_startup` (offscreen UI), plus existing telemetry/config tests. Qt SDK was absent in the authoring environment; CMake configuration stopped at find_package(Qt6). Tests are supplied but have not been run there. Start with SITL or a disarmed controller without propellers. Use a disposable file and directory for write/delete testing; do not test against flight configuration files or existing logs. Sources: https://mavlink.io/en/services/ftp.html ; https://mavlink.io/en/guide/crc.html ; https://github.com/ArduPilot/ardupilot/blob/master/libraries/GCS_MAVLink/GCS_FTP.cpp

### Open in the desktop text editor

Select one file and click **Open**, press Enter, double-click it, or use
**Open with Text Editor** in its context menu. Directories still open as
folders. Local files open in place (even without a vehicle connection).
Remote files are downloaded into a unique private directory under the
application cache and opened only after the download and session close succeed.
A cancelled or failed preview is discarded. Successful preview copies remain
in the cache so the external editor can keep working after ArduPlanner closes.
Saving in the editor does not upload changes to the flight controller.
The launcher tries GNOME Text Editor, gedit and other installed graphical text
editors; it does not execute the selected file. Install `gnome-text-editor` or
`gedit` if none is available. For binary logs use Download and a log viewer.

## Terminal shortcuts

Use Ctrl+J or the terminal toggle in Files to hide or show the panel. The terminal header also has a Hide button; use Show terminal in the page header to bring it back. The application remembers the visibility preference. Hiding keeps the current input and output in memory, and transfers continue.

Tab completes the word at the cursor. Repeat Tab or use Shift+Tab to cycle matches. Enter or Run executes the completed line. Up and Down browse command history. Completion uses the displayed directories only. For example, `put` suggests local files, `get` suggests remote files and `cd` suggests remote folders. Open a subdirectory before completing its contents. Names containing spaces are quoted automatically.
