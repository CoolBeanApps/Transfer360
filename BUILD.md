# Building Transfer360

The source archive contains application source and generated font assets. It does not include proprietary SDK tools, a console exploit or a homebrew launcher. The Xbox must already be able to launch unsigned homebrew, as with Jellyfin360.

## Xbox executable

The build needs an installed Xbox 360 XDK with its compiler, libraries and `imagexex.exe`. The source targets the classic XDK C++ compiler. On Windows:

```text
python scripts/build.py --xdk C:\Path\To\XDK
```

On Linux, use a compatible Windows executable loader and the isolated linker setup from your existing native build environment:

```text
python3 scripts/build.py --xdk /path/to/XDK --wibo /path/to/patched/wibo --linker /path/to/isolated/link.exe
```

The current development executables use the supplied XDK 21256.3 compiler and the Linux OXDK backend described below. The Windows and isolated-linker routes remain available. Build output goes to `build/default.xex` and `build/updater.xex`; `build/build.json` records its SHA-256 and source hashes. The homebrew title ID is `0x54333630`. This is an unsigned homebrew development executable, not a stock-console signature.

`configure_xex.py` handles the newly generated development executable for unsigned homebrew loading. Its existing source comments identify the public-domain header-layout reference. It does not produce a Microsoft signature.

The app links the bundled libsmb2 Xbox 360 client for direct SMB2/3 downloads. Source and LGPL 2.1 terms are in `vendor/libsmb2`. The normal build compiles that source alongside the app so it can be rebuilt with a modified library.

## Companion and tests

Python 3.12 uses only the standard library:

```text
python3 bridge/bridge.py --data ./state --share ./shared --port 8100
python3 -m unittest discover -s tests -v
```

To exercise the direct SMB path with a loopback test server, install the fixture dependency in a test environment and run:

```text
python3 -m pip install impacket==0.13.0
python3 tests/run_native_runtime.py --smb
```

The integration fixture opens a real local passive FTP server and local HTTP companion. The Google contract fixture uses a local fake OAuth callback and Drive API. No account, internet FTP server or user library is used by the tests.

The portable C++ checks and native UI previews can be built with a normal C++ compiler:

```text
g++ -std=c++11 -DTRANSFER360_HOST -Inative native/core.cpp native/xbbm.cpp native/qrcodegen.cpp tests/native_test.cpp -o build/native_test
./build/native_test
g++ -std=c++11 -DTRANSFER360_HOST -Inative native/core.cpp native/xbbm.cpp native/qrcodegen.cpp native/ui.cpp tests/preview.cpp -o build/preview
python3 scripts/assets.py
python3 scripts/render_preview.py
```

The asset and preview scripts need Pillow and Liberation Sans (the `fonts-liberation` package on Debian). `scripts/assets.py` regenerates 13 native bitmap font sizes, integer advances and the matching host-preview metadata. Run it before rendering previews. The preview uses those exact bitmap pixels, with no vector-font substitution. The native renderer batches geometry and multiplies both RGB and alpha in its own shader, with a solid dark clear color.

## Native transfer and freeze regression checks

```text
python3 tests/run_native_runtime.py
```

This compiles the actual networking, persistence, queue and download functions from `native/main.cpp` against small POSIX adapters for the platform APIs. It runs those functions against the Python companion and a separate local HTTPS fixture for GitHub, with temporary Xbox-style drives, actual file bytes and injected storage/network stalls. OpenSSL generates a temporary test certificate. The native TLS client checks that certificate and exercises the same redirect, catalog, download and extraction paths as the Xbox build. It checks that UI snapshots/navigation stay accessible while settings or payload writes are blocked, downloads finish with identical bytes, a truncated transfer resumes correctly, cancellation and deadlines stop stalled reads, and restart recovery leaves pending transfers paused.

The host test excludes the Xbox GPU and platform thread launcher. It does not emulate the Xbox file driver, system Guide or PowerPC scheduler. It requires a POSIX host, a C++11 compiler and Python 3.12. The SDK build separately validates compilation and linking of those platform-specific paths.

## Packaging

Regenerate the offline support QR with `python3 scripts/support_assets.py` whenever the version changes. The SDK compiler builds the app and separate installer. The app also compiles the bundled Mbed TLS client and Mark Adler's puff DEFLATE decoder. The optional Linux backend below uses OXDK360 to translate the compiler's Xenon COFF objects and XDK libraries, link with its Xenon LLVM build, and produce the XEX with `cxex`. It keeps the SDK compiler ABI for both application and libraries and runs OXDK's structural checks after setting this project's title ID and socket flags. It does not skip unsupported relocations in application objects.

```text
python3 scripts/build.py --xdk /path/to/XDK --wibo /path/to/wibo --oxdk /path/to/OXDK --llvm /path/to/Browser360-Xenon-Clang22-Linux-x64
```

The 0.3.1 development package uses this backend with OXDK commit `b175c2c16446f0af33b75cb49a7140d6a2cab3b5`. Its XEX structure checks pass; execution on a console remains unverified. No SDK, compiler, or debug-server binaries are included in the release.

After building, rendering previews and updating the validation notes:

```text
python3 scripts/package.py
```

The packaging script needs PyYAML. It embeds the companion in the ZimaOS YAML, verifies the package checksum and creates a source ZIP. Without `build/default.xex` and `build/build.json`, it assembles `Transfer360-v0.3.1-dev.1-bridge-preview.zip` without a console executable. After the XDK build it assembles `Transfer360-v0.3.1-dev.1.zip` with the new XEX. It never downloads compiler tools or substitutes another app's XEX.

`python3 scripts/check_installer.py` starts the exact embedded server payload in a temporary directory, pairs a client, transfers and resumes real bytes, restarts it, and verifies that the pairing survives. This checks the payload bootstrap outside Docker; it does not validate an actual ZimaOS custom-app import.

## Update installation regression checks

```text
g++ -std=c++11 -DTRANSFER360_HOST -Inative native/core.cpp native/xbbm.cpp native/qrcodegen.cpp tests/update_install_test.cpp -o build/update_install_test
mkdir -p build/install-test
build/update_install_test build/install-test
```

These tests use the real native install/recovery implementation and filesystem adapter with temporary host files. They verify SHA-256 against known vectors, fail each replacement, terminate a process after each replacement, recover from the journal, and check that pairing/queue files remain unchanged. The native runtime integration also exercises report creation and a verified update download against the HTTPS fixture while the Xbox model is unpaired. No test submits a real bug report or publishes a release.
