# Transfer360 0.2.4-dev.1 validation

This package contains newly compiled Xbox 360 PowerPC executables for the app and its installer.

- All 45 Python companion tests pass, including transfers, pairing, private bug reports, and compatibility with earlier update clients.
- The native runtime tests run the Xbox controller actions, HTTPS client, release selector, archive reader, and installer against a local GitHub fixture. The check and installation work with the Xbox model unpaired and the companion worker busy. The companion receives zero update requests.
- The TLS tests cover a rejected certificate, validated API and asset hostnames, GitHub's release asset redirect, and chunked responses. The runtime refuses a short response and a ZIP with the wrong SHA-256 digest. Canceling a stalled HTTPS response returns promptly and leaves no install marker.
- The installer tests cover all six application files, failed replacements, journal recovery, and rollback. Pairing and queue files are preserved. Native controller tests cover both release channels, visual Settings order, and install confirmation.
- The SDK compiler and OXDK360 linker build both executables. Both pass the XEX structure checks. Build metadata records the hashes of the executables and their native source inputs.
- The shipped ZIP is checked with the native ZIP reader and the embedded companion package checks. The package contains no SDK binaries or credentials.

Physical Xbox boot, Internet connectivity, and the installer handoff still need a console test. The host fixture exercises the native code with a locally trusted certificate and temporary drive folders.
