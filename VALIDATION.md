# Transfer360 0.3.2-dev.1 validation

This package contains newly compiled Xbox 360 PowerPC executables for the app and its installer.

- All 45 Python companion tests pass, including transfers, pairing, private bug reports, and compatibility with earlier update clients.
- The native host runtime signs in to a loopback SMB2 server and opens the same share from an address with a literal space and an SMB URL with `%20`. It distinguishes a failed TCP connection, a failed SMB handshake, a rejected sign-in, a denied share, and a missing share. It also lists disk shares, downloads a folder, and resumes a paused file byte for byte.
- Connection tests cover multiple saved servers, migration from a single saved address, and password masking and reveal.
- The native UI previews render fifteen screens from the shipped Liberation Sans atlas with zero clipped sample strings. Controller tests cover the two-column Settings layout, accent picker, full keyboard and number pad, and SMB help.
- The native runtime tests run the Xbox controller actions, HTTPS client, release selector, archive reader, and installer against a local GitHub fixture. The check and installation work with the Xbox model unpaired and the companion worker busy. The companion receives zero update requests.
- The TLS tests cover a rejected certificate, validated API and asset hostnames, GitHub's release asset redirect, and chunked responses. The runtime refuses a short response and a ZIP with the wrong SHA-256 digest. Canceling a stalled HTTPS response returns promptly and leaves no install marker.
- The installer tests cover all six application files, failed replacements, journal recovery, and rollback. Pairing and queue files are preserved. Native controller tests cover both release channels, visual Settings order, and install confirmation.
- The SDK compiler and OXDK360 linker build both executables. Both pass the XEX structure checks. Build metadata records the hashes of the executables and their native source inputs.
- The shipped ZIP is checked with the native ZIP reader and the embedded companion package checks. The package contains no SDK binaries or credentials.

The Xbox SMB socket uses the same XNet TCP option as Transfer360's HTTPS client. Physical Xbox startup, the XNet handshake with ZimaOS, display output, and installer handoff still need console testing. The host fixtures use loopback servers and temporary drive folders.
