# libsmb2 in Transfer360

The client sources come from [libsmb2-7.0.0](https://github.com/sahlberg/libsmb2/tree/libsmb2-7.0.0). The GitHub source ZIP SHA-256 is `1994ea8b5f970b568af17594a6a7c1e1ca2cd4e2b315b5e35454053ce7b30613`. See `COPYING` and `LICENCE-LGPL-2.1.txt` for licensing.

The Xbox 360 port uses the upstream platform configuration and build definitions. Local changes make three declarations compatible with the XDK C compiler, use the console's random-number generator, and honor `O_NOFOLLOW` when opening downloaded files. The Xbox 360 TCP client uses the write and exception sets from XNet select to finish a connection. The app uses the bundled SMB share-enumeration client. The separate DCE/RPC library is unnecessary for this build.

Run `scripts/build.py` with the SDK and compiler described in `BUILD.md` to rebuild or relink the application with this library.
