# Transfer360 0.1.2 validation

This release updates the Xbox client. The ZimaOS companion and YAML remain at 0.1.1 with the same protocol and shared-folder configuration.

## Reproduced defect

The previous client saved settings and the queue while holding the shared UI-state lock. A host regression test using that original code deliberately blocks a settings write and demonstrates that the UI cannot acquire its lock. With the patched code, the same stall leaves UI state accessible. This reproduces an application freeze mechanism; it does not establish that the user's complete console/Guide lockup has been reproduced.

## Changes

- Settings, queue and log writes run on one dedicated I/O worker. Producers only signal a new revision or append a bounded in-memory log message.
- Storage queries, queue persistence and GPU drawing do not hold the shared UI-state lock. Frame snapshots copy at most eight rows per file pane and four transfers.
- The 64 KiB stack payload buffer is replaced with a 16 KiB heap buffer. All background workers receive explicit 256 KiB stacks, lower priorities and hardware-thread assignments.
- Network sockets stay nonblocking. Select polling checks pause/cancel/shutdown and enforces absolute deadlines; the transfer yields between storage chunks.
- Incomplete queue entries reopen paused. Atomic state writes retain backups; an intentionally empty queue no longer restores stale rows from its backup.
- Logs record preparation, connection, first write, progress, finalization and failures without pairing keys. Shutdown continues presenting frames while workers stop.

## Completed checks

- A new PowerPC XEX compiled and linked with the real SDK. Build metadata records executable and source hashes.
- Portable native checks cover listings, 64-bit sizes, FATX names, paths, addresses, stick dead zones/repeats and navigation into all menus. A 10,000-entry model produces bounded frame snapshots with the correct selection and totals.
- The actual native runtime functions ran against the real companion using POSIX platform adapters. Fault cases deliberately stall settings and payload writes, withhold HTTP headers and cut a stream mid-file. Checks cover UI-lock access during stalls, download enqueue during a stalled save, byte-identical 1 MiB transfer, existing-file protection, exact resume, empty files, pause cancellation, deadlines, pairing/paused-queue recovery, an empty persisted queue and diagnostic redaction.
- The existing bridge regression suite and exact embedded installer checks validate compatibility, full and resumed file bytes, extra folder exports and saved pairing.
- Package integrity and matching executable/source bytes are checked during release assembly. Native UI previews use sample data.

## Hardware limits

The user's Xbox 360 hard freeze cannot be reproduced on this host. The host adapters do not emulate the Xbox kernel, file driver, GPU, Guide or scheduler. The new executable still needs a physical console transfer test, especially on the affected HDD/USB destination. If it still freezes, `transfer360.log` should identify the last transfer phase; copy it from beside `default.xex` after restarting.
