# Transfer360 0.2.1-dev.1

A separate Xbox 360 download app with a native dark interface. Browse local shared folders and FTP sources from a ZimaOS companion, choose an Xbox hard-drive or USB folder, and download files or whole folders. This development update adds Google Drive browsing through a phone sign-in, a local bridge and a separately hosted HTTPS OAuth callback. See [GOOGLE-DRIVE.md](GOOGLE-DRIVE.md) for setup and limitations.

## GitHub update checks

Once paired, the Xbox checks for a newer developer pre-release at startup. You can check again in **Settings → Check for updates**. The Xbox displays the available version; download the versioned Xbox ZIP on a computer from [Transfer360 Releases](https://github.com/CoolBeanApps/Transfer360/releases), close the app, and replace the installed `USB/Transfer360` files. Keep your `transfer360.cfg`, queue file and partial downloads. This build does not install updates automatically.

The ZimaOS companion makes a read-only HTTPS request to GitHub's public releases API. It only accepts a published pre-release with a matching versioned Xbox ZIP and SHA-256 digest. A paired Xbox talks only to its companion, and its pairing key is never sent to GitHub. An official build will check the stable channel instead. Update checks need the new companion and internet access from ZimaOS; if GitHub is unavailable, transfers still work. The companion caches the release list for 15 minutes.

**Build status:** `Transfer360-v0.2.1-dev.1.zip` contains a newly compiled PowerPC `USB/Transfer360/default.xex`, the companion installer, source and native UI previews. The Google integration and UI have host tests; a physical console and real Google sign-in have not been tested. Google Drive remains disabled until an HTTPS OAuth callback and Google client are configured.

## Previous Xbox update (0.1.2)

1. Restart the console if it is still frozen, and close Transfer360 before copying files.
2. Merge the **contents of `USB/Transfer360`** into your existing Transfer360 folder and replace the supplied files. Keep `transfer360.cfg`, queue files and existing partial downloads.
3. Continue using the installed ZimaOS companion for that earlier fix. Google Drive and update checking require the new development companion. Google Drive also needs a configured callback service.
4. Existing unfinished downloads reopen **paused**. Go to **Transfers** and press **A** on one item to resume it. Newly queued downloads still start normally.

The update moves settings, queue and log writes onto a dedicated I/O worker, outside the UI lock. Rendering uses a bounded snapshot outside that lock as well. Payload buffers are allocated on the heap, workers use explicit 256 KiB stacks and lower-priority hardware threads, network waits are cancellable and bounded, and transfer phases are recorded in the debug log.

A stalled disk driver can still delay a storage operation; this change keeps that work out of the app's UI lock. Actual Xbox file-driver, GPU and Guide behavior require a console test. If it still locks up, send `transfer360.log` from beside `default.xex` after restarting.

## Install the Xbox app

1. Extract this package on your computer.
2. Copy the entire `USB/Transfer360` folder to your Xbox hard drive or USB drive. Keep `assets` beside `default.xex`.
3. Launch `Transfer360/default.xex` from Aurora or your existing homebrew launcher.

Use a separate Transfer360 folder. This app is independent of Jellyfin360 and uses its own settings, pairing keys and logs.

## Install the ZimaOS companion

1. In ZimaOS, use **+ → Install a customized app → Import → Docker Compose**.
2. Import the entire `ZimaOS/Transfer360-ZimaOS.yml` file and install it.
3. Open the Transfer360 tile, or visit `http://YOUR_ZIMAOS_IP:8100`.
4. Put the files you want to download in **`/DATA/Transfers`** on ZimaOS. Create the folder first if your custom-app importer requires the host folder to exist.
5. On Xbox, open **Connection → Find on local network**. It also searches automatically on first launch. Select **Enter pairing code** and enter the six-digit code displayed in the dashboard.
6. If discovery fails, use **Server address** and enter `YOUR_ZIMAOS_IP:8100`, then pair.
7. Browse files, select a file or folder, and press **RB** to download it. **X** refreshes both file panes and available storage space.

The dashboard has no bridge password. It is intended for a trusted local network; anyone who can open it can add or remove sources and pair or unpair consoles. Pairing codes expire after ten minutes and work once. The Xbox saves its connection key after pairing.

The installer automatically starts the companion after server reboots. It downloads the official `python:3.12-slim` runtime on first installation; application code is embedded in the YAML, with a checked SHA-256 digest. No pip packages, computer running alongside the server, Jellyfin installation, or video conversion are needed.

## Choose which ZimaOS folders are accessible

The **SHARED FOLDERS: EDIT THIS SECTION** block is near the top of `Transfer360-ZimaOS.yml`, before the embedded application code. It contains:

```yaml
    volumes:
    - type: bind
      source: /DATA/Transfers   # Change this to your actual ZimaOS folder
      target: /shares          # Keep this as it is
      read_only: true
```

Change only the shared folder's `source` to the full host path you want to expose, for example `/DATA/Downloads`. The Xbox can browse that folder and its children. `TRANSFER360_SHARE_NAME` sets its display name on Xbox. A read-only mount lets the app read source files without changing or deleting them.

To share another folder as a separate entry:

1. Uncomment the four-line optional volume example beside the primary share, and set its `source`, for example `/DATA/Games`. Keep its `target` as `/shares-games`.
2. Set the nearby environment value to this **single YAML string**, including the outside single quotes:

```yaml
      TRANSFER360_EXTRA_SHARES: '[{"id":"games","name":"Games","path":"/shares-games"}]'
```

3. Apply the updated custom-app definition and restart the companion. Press X on Xbox to refresh the browser. The new **Games** source appears at **All sources**; press B to return there if you are inside a source.

For more folders, add another read-only bind with a unique container `target`, then add one JSON object with a unique `id` and that matching `path` to the array. Choose any readable ZimaOS host folder, including a mounted disk's path. Create the host folder first if your importer requires it.

The separate `/DATA/AppData/transfer360` → `/data` mapping stores pairing and FTP settings. Keep that mapping when changing shared folders. Existing primary-share paths and pairing remain compatible; changing a source file or its root causes old partial downloads to be rejected rather than combined with different content.

## Add an FTP source

On the dashboard, choose **Add an FTP server**, enter its address, port, username, password and root folder, then choose **Test connection and save**. Explicit FTPS with certificate verification is available. Passive FTP is used. Refresh files from Xbox **Settings → Refresh files and storage** to see the new source.

This release uses the companion for both the local shared folder and FTP/FTPS sources. FTP credentials are stored in the companion's protected settings file and are not sent to the Xbox. Transfers are relayed; the companion does not store an extra copy of each downloaded file. SFTP over SSH and implicit FTPS are not implemented.

## Controller

| Control | Action |
|---|---|
| Left from the server pane, or LB | Focus the sidebar menu; LB also returns to the current page |
| Up / down in the sidebar | Select Browse, Transfers, Connection or Settings |
| A or Right in the sidebar | Open the selected page |
| D-pad or left stick | Move selection; deliberate stick movement with a dead zone and repeat delay |
| Left / right in Browse | Move between the sidebar, server pane and Xbox pane |
| A in Browse | Open the selected folder |
| X in Browse | Refresh both file panes and free space, keeping the selected file when it still exists |
| RB in the server pane | Queue the selected file or folder |
| Y in Browse | Use the currently open Xbox folder as the download destination |
| B in Browse | Go to the parent folder |
| A in Transfers | Pause a queued/active transfer, resume a paused transfer, or retry a failed one |
| X in Transfers | Cancel the selected transfer |
| Y in Transfers | Remove completed and canceled entries from the queue |
| Start in Transfers | Pause or resume the whole queue |
| A or Right on Accent color | Change Mint, Ocean, Violet or Amber; Left opens the sidebar |
| Back | Confirm return to the system dashboard |

The current built-in numeric keyboard accepts IPv4 addresses and pairing codes without a signed-in Xbox Live profile. **A** types the selected character, **X** deletes, **Y** inserts a dot, **Start** confirms and **B** cancels. Hostnames and multiple saved server profiles are still pending.

The default destination is `Hdd1:\Transfers`, falling back to USB or app storage when needed. The folder is created on the first download. You can browse an existing folder in the right pane and press Y to use it instead. Existing destination files are never overwritten.

## Resume and limits

- Transfer progress shows bytes, percentage and speed. The UI, transfer, control and state/log-writing work use separate threads. File writes and GPU calls do not hold the shared UI-state lock.
- Interrupted or paused downloads use a small `T3_*.part` file and an identity sidecar in their destination folder. The app checks the source size, modification identity and returned byte range before resuming. Restarting the app reloads unfinished queue entries as paused, ready for a manual resume.
- Canceled transfers retain their partial data. Queue the same source and destination again to resume it. Remove the corresponding `T3_*.part` and `.part.id` files if you want to discard it or restart after the source changed. Clearing canceled rows does not delete partial data.
- FTP servers must support binary downloads and size queries. Resuming additionally requires modification timestamps and the FTP REST command. If those are unavailable, a fresh full download can still work, but an interrupted partial must be removed before retrying.
- Files over **4 GiB minus 1 byte** are skipped to fit the Xbox filesystem. Use split files or extracted folders for larger items. This app does not unpack ZIPs or install downloaded apps automatically.
- Filename components are made compatible with FATX and limited to 42 characters, with a deterministic suffix when changed. Names with characters the bundled font cannot display appear with replacement glyphs on screen. Source files are left untouched.
- Destination paths longer than 235 characters and conflicting queue destinations are skipped. The saved queue is limited to 10,000 entries; folder jobs are limited to 10,000 files and 32 directory levels. Clear finished entries before adding more if the queue is full. Shorten or split a folder if necessary.
- One transfer runs at a time per console. A companion accepts up to four simultaneous file streams.

## Logs and saved state

Xbox files, beside `default.xex`:

- `transfer360.log` and `transfer360.old.log`: network, storage and completion/failure messages. Upload these when reporting a problem.
- `transfer360.cfg` and `.backup`: saved server, pairing key, destination and accent.
- `transfer360-queue.txt` and `.backup`: saved queue and recovery copy. These contain connection keys; use the log files when sharing diagnostics.

ZimaOS files:

- `/DATA/AppData/transfer360/settings.json`: paired-console key hashes and FTP source settings. Keep this data folder when reinstalling.
- `/DATA/AppData/transfer360/transfer360-bridge.log`: rotating companion log.
- `/DATA/Transfers`: files exposed to the Xbox through a read-only container mount. Change the shared folder's host `source` near the top of the YAML to share another folder instead. Optional extra folders have their own read-only bindings.

Ports: **TCP 8100** for the dashboard/file relay and **UDP 8101** for discovery. These are separate from Jellyfin360's ports.

## Included source and validation

`Source/Transfer360-Source.zip` contains the native client, companion, tests, asset generators, packaging scripts and build instructions. `VALIDATION.md` lists completed checks and the remaining physical-hardware tests. `Preview` images are rendered from the native UI's draw calls with sample data; they are not console screenshots or performance measurements.

Documentation used for the package format and transfer protocols:

- [ZimaOS Compose and x-casaos reference](https://www.zimaspace.com/docs/developer/app-store-compose-x-casaos)
- [FTP extensions, RFC 3659](https://www.rfc-editor.org/info/rfc3659/)
- [HTTP semantics, RFC 9110](https://www.rfc-editor.org/info/rfc9110/)
