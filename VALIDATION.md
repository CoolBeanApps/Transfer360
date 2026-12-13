# Transfer360 0.2.3-dev.1 validation

This development package contains newly compiled PowerPC app and installer executables from the included source. No older executable is substituted.

## Checks completed

- 45 Python tests pass. They cover companion file/FTP/Google behavior, release selection and validation, XBBM channel isolation, previous-version opt-in, release notes, authenticated XBBM routes, explicit TXT upload, independent phone/TXT receipts, frozen retry data, summary/event selection, private-field rejection, expiry, and legacy endpoint compatibility.
- The actual native controller handler runs in the runtime integration tests. Right highlights a color without applying it; A applies; Left stays in the picker; B returns to the sidebar; Settings Down follows the displayed rows. Updates and reports open the real XBBM pages and return to the same Settings row. Install requires confirmation, canceling confirmation queues nothing, and Cancel download reaches the real cancellation flag.
- The native runtime connects to the real local companion using temporary Xbox-style drives and controlled GitHub/website fixtures. It generates a private QR before upload, detects a phone-first report, explicitly uploads selected diagnostics, reuses frozen bytes for retries, parses the release catalog, cancels preparation without installing, rejects corrupted update bytes, stages six verified files and launches the separate installer path. XBBM preferences survive reload. File bytes, resume, timeout/cancellation, pairing preservation, recovery and stalled I/O checks pass.
- Native installer tests use real temporary files and the same install/recovery routine as the Xbox helper. SHA-256 known vectors pass. Each of six file replacements is failed and each of six is interrupted by terminating a child process. Recovery restores the old app while preserving settings/queue. Missing originals, corrupt staging and recovery without the staged manifest are covered.
- Portable navigation tests cover the sidebar order (Connection, Browse files, Transfers, Settings), spatial Connection and report grids, vertical Settings/update buttons, color selection/application boundaries, history, disabled module actions, keyboard isolation and bounded snapshots with 10,000 entries.
- An independent ZXing decoder reads the native-generated report and Google QR previews and matches their exact expected URLs. The report preview uses `example.invalid` and submits nothing.
- UI previews come from native draw calls with the exact shipped bitmap atlas and integer glyph advances. All 13 font banks have visible glyphs, valid atlas bounds and white RGB in transparent gutters. The 10 sample screens have no clipped text. These are host previews, not Xbox screenshots or GPU performance measurements.
- The SDK compiler builds six native translation units. The Linux linker uses OXDK360 commit `b175c2c16446f0af33b75cb49a7140d6a2cab3b5` and its Xenon LLVM build to translate/link SDK objects and libraries. Both XEX files pass integrity and structural checks. The app uses title ID `0x54333630` and socket/system flags `0x41`. Source and executable SHA-256 values are recorded in `Source/build.json` and verified during packaging.
- The embedded companion payload is checked outside Docker with real pairing, full/resumed transfers, extra shares and restart. The final ZIP is accepted by the same fixed-six-file validator used for GitHub update downloads.

## Still requires a live test

A physical Xbox 360 must verify boot, native GPU text sampling, controller feel, phone scanning from the television, app-to-installer launch, FATX replacement/write-through behavior, recovery after interruption and relaunch. Host tests cannot establish console-driver behavior.

The reporting UI and protocol follow the existing Jellyfin360 module and Cool Bean Apps TXT receiver. No live report was submitted. GitHub asset/install tests use controlled local fixtures; no real self-update was installed and this build has not been published as a GitHub release. Only compatible published packages can be offered by the updater. Import the updated companion YAML once for the XBBM endpoints. Xbox self-updates leave that server container unchanged.

Google Drive still requires a configured real OAuth client and HTTPS callback for consent testing. Google Docs export, shortcuts, shared drives, hostnames and multiple saved companion profiles are outside this update.
