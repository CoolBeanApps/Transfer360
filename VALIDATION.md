# Transfer360 0.2.1-dev.1 validation

This is a development snapshot. The Google Drive feature uses an independently hosted HTTPS OAuth callback, a local bridge, and a QR sign-in page for a phone on the same LAN. Ordinary Drive files stream from Google through the bridge to the paired Xbox. A local contract test exercises this path with a fake Google server, including exact byte-range resume.

The paired Xbox can request a GitHub release check through the companion. It reports a newer version in Settings without downloading or replacing the running app. The companion selects published releases by semantic version, channel, exact Xbox ZIP name and GitHub SHA-256 asset digest. Tests use fixture release metadata, with no GitHub credentials or live update download.

## Checks completed

- Existing bridge integration tests for local shares, FTP, pairing, file transfer and resume.
- Google Drive OAuth callback, QR response, source listing, full file download and byte-range resume against local fake services.
- Update release selection, channel isolation, invalid metadata, cached HTTPS fetch, response bounds and pairing on the update endpoint.
- Native runtime host checks against the real bridge, including cancellation, persistence, stalled I/O and resumed transfers.
- Native UI drawing through a host compiler, including a Google QR overlay preview. The preview is generated from draw calls, not captured on a console.
- Exact embedded ZimaOS payload boot, dashboard, pairing, 2 MiB transfer, resume, extra share and restart using the installer check.
- The native PowerPC client compiled, linked and passed `imagexex` using the supplied XDK 21256.3. `build/build.json` records the executable and source hashes. Package assembly checks the XEX against that build output.

## Outstanding checks

- Xbox GPU, input, QR scanning and physical transfer behavior are unverified on actual hardware.
- A real Google OAuth client, HTTPS callback deployment and account are needed to test consent and a real Drive download.
- A physical console and a live GitHub release check are still untested. Applying an update remains a manual file replacement after closing the app.
- Google Docs export, Drive shortcuts, shared drives, hostnames and multiple saved bridge profiles are not implemented.

The previous 0.1.2 XEX had a separate SDK build and host freeze regression validation. This development executable is newly built from the modified source, but a successful link is not a console test.
