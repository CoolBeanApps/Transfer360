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

The 0.2.1 development executable was compiled with the supplied XDK 21256.3, a patched Wibo loader and an isolated linker with the open-source PDB shim. Build output goes to `build/default.xex`; `build/build.json` records its SHA-256 and source hashes. The homebrew title ID is `0x54333630`. This is an unsigned homebrew development executable, not a stock-console signature.

`configure_xex.py` handles the newly generated development executable for unsigned homebrew loading. Its existing source comments identify the public-domain header-layout reference. It does not produce a Microsoft signature.

## Companion and tests

Python 3.12 uses only the standard library:

```text
python3 bridge/bridge.py --data ./state --share ./shared --port 8100
python3 -m unittest discover -s tests -v
```

The integration fixture opens a real local passive FTP server and local HTTP companion. The Google contract fixture uses a local fake OAuth callback and Drive API. No account, internet FTP server or user library is used by the tests.

The portable C++ checks and native UI previews can be built with a normal C++ compiler:

```text
g++ -std=c++11 -DTRANSFER360_HOST -Inative native/core.cpp tests/native_test.cpp -o build/native_test
./build/native_test
g++ -std=c++11 -DTRANSFER360_HOST -Inative native/core.cpp native/ui.cpp tests/preview.cpp -o build/preview
python3 scripts/render_preview.py
```

The asset and preview scripts need Pillow and DejaVu Sans. `scripts/assets.py` regenerates the bundled bitmap font and width table. The native renderer batches geometry and multiplies both RGB and alpha in its own shader, with a solid dark clear color.

## Native transfer and freeze regression checks

```text
python3 tests/run_native_runtime.py
```

This compiles the actual networking, persistence, queue and download functions from `native/main.cpp` against small POSIX adapters for the platform APIs. It runs those functions against the real Python companion with temporary Xbox-style drives, actual file bytes and injected storage/network stalls. It checks that UI snapshots/navigation stay accessible while settings or payload writes are blocked, downloads finish with identical bytes, a truncated transfer resumes correctly, cancellation and deadlines stop stalled reads, and restart recovery leaves pending transfers paused.

The host test excludes the Xbox GPU and platform thread launcher. It does not emulate the Xbox file driver, system Guide or PowerPC scheduler. It requires a POSIX host, a C++11 compiler and Python 3.12. The SDK build separately validates compilation and linking of those platform-specific paths.

## Packaging

After building, rendering previews and updating the validation notes:

```text
python3 scripts/package.py
```

The packaging script needs PyYAML. It embeds the companion in the ZimaOS YAML, verifies the package checksum and creates a source ZIP. Without `build/default.xex` and `build/build.json`, it assembles `Transfer360-v0.2.1-dev.1-bridge-preview.zip` without a console executable. After the XDK build it assembles `Transfer360-v0.2.1-dev.1.zip` with the new XEX. It never downloads compiler tools or substitutes another app's XEX.

`python3 scripts/check_installer.py` starts the exact embedded server payload in a temporary directory, pairs a client, transfers and resumes real bytes, restarts it, and verifies that the pairing survives. This checks the payload bootstrap outside Docker; it does not validate an actual ZimaOS custom-app import.
