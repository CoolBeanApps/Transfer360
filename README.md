# Transfer360 0.3.2-dev.1

Transfer360 downloads files and folders from SMB shares to your Xbox 360 hard drive or USB storage.

## Connect to your server

1. Use an existing SMB2 or SMB3 share on your NAS, PC or server. Give your SMB account read access to the folder you want to download.
2. In **Connection**, enter the **Server address**, **Username** and **Password**. Select **Connect**.
3. Open a share, select a file or folder and press **RB**. In the Xbox storage pane, open a folder and press **Y** to make it the download destination.

Enter the server's local IPv4 address or a hostname the Xbox can resolve. Add the share name to open it directly, such as `192.168.1.20/Downloads` or `smb://nas.home/Downloads`. Windows share paths like `\\nas.home\Downloads` also work. The app uses SMB signing and the standard SMB port, TCP 445. Domain accounts can use `DOMAIN\username`.

Keep spaces in share names, as in `192.168.1.20/Shared Files`. Press **Y** to insert a space. Copied SMB URLs such as `smb://nas.home/Shared%20Files` also work.

Select **Save server** to keep the address and username. Use **Saved servers** to pick one or remove an entry. Passwords stay in the running app. Enter the password again after relaunch, and sign in to the matching account before resuming a saved SMB transfer.

Press **X** on Connection for SMB help. If you use ZimaOS, open Files, choose **Share Samba** for the folder, and grant your member account read access. Use the share address and credentials assigned to that account. [ZimaOS Samba share setup](https://www.zimaspace.com/docs/zimaos/samba-member-setup).

## Settings

Settings has two columns. Open **Accent color** to choose a color. Ocean is the default for fresh installs. The muted Dropbox and Google Drive entries mark future direct connections. **Settings → Companion** opens companion pairing and the bridge-based Google Drive connection.

## XBBM update and report tools

XBBM provides the shared update and private bug-report screens. Its panel geometry and report flow follow Jellyfin360, configured for **CoolBeanApps/Transfer360**. See [XBBM.md](XBBM.md) for the reusable module and transport contract.

To get direct updates on an older build, copy the supplied `USB/Transfer360` contents into the app folder once. Preserve the existing configuration, queues and downloads. The Xbox connects directly to GitHub with its own Internet connection, including when the companion is offline or unpaired.

In **Settings → Check for updates**, choose **Developer** for prereleases or **Official** for stable releases, then **Check for updates**. Release notes and a compatible previous-version list appear in the same window. Automatic checks can be switched on or off; they never install without confirmation. A channel switch can offer an older release from that channel, and the confirmation shows both installed and selected versions.

Select **Download and install** and confirm. The Xbox downloads the versioned ZIP from `CoolBeanApps/Transfer360` over certificate-verified HTTPS, checks GitHub's SHA-256 digest and extracts the six application files. It pauses transfers, saves state and starts the separate installer. Use **Cancel download** or B during preparation to stop without changing installed files. After preparation, the installer backs up the app, replaces the allowlisted files and reopens Transfer360. Unfinished transfers reopen paused. Keep the console powered on during installation.

Only the two executables and four supplied asset files can be replaced. Pairing, source credentials, configuration, queues and downloads remain outside the install list. The helper attempts rollback after a failed install. Opening Transfer360 after an interrupted install starts recovery; `install.xex` in the same folder can also be launched from your dashboard. Backups remain in `update-backup`. Host recovery tests pass; physical Xbox verification is still required.

Only published compatible packages with SHA-256 digests are shown. Older versions without the separate installer are excluded. Updates need Internet access on the Xbox, an accurate console clock for HTTPS certificate checks, and free space beside the app for staging and backup.

In **Settings → Report a bug**, the private QR appears immediately, before any diagnostic upload. Scan it and describe the issue on your phone. The screen separately shows whether the phone description and Xbox diagnostic TXT have arrived. They can be submitted in either order. Select **Include app summary** and **Include safe log events**, then explicitly select **Send Xbox diagnostics**. Summary means anonymous uptime, transfer counts, menu/update state and free space. Safe events are a fixed list of event names, never raw log lines. Once sending begins, selections and diagnostic bytes stay fixed for retries.

Reports go to the existing private Cool Bean Apps website inbox and need no GitHub account. Credentials, addresses, filenames and paths are excluded. The QR uses the same `/bug-report/` link and `/api/bug-reports/{id}/upload.txt` TXT receiver as Jellyfin360. The private report ID joins the phone and Xbox parts; the link expires 24 hours after the first submission. The QR works without pairing; sending diagnostics and checking status use the paired companion. X refreshes report status manually, and it also polls while open. Close and reopen after completion or expiry to make a new report.

This package contains the PowerPC app and installer executables, source, native UI previews and the optional companion YAML. See [VALIDATION.md](VALIDATION.md) for host tests and console checks.

## Update an existing installation

1. Close Transfer360 before copying files.
2. Merge the contents of `USB/Transfer360` into the existing app folder and replace the supplied files. Keep `transfer360.cfg`, queue files and partial downloads.
3. Existing unfinished downloads reopen paused. In Transfers, press A on an item to resume it. Newly queued downloads start normally.

## Install the Xbox app

1. Extract this package on your computer.
2. Copy the entire `USB/Transfer360` folder to your Xbox hard drive or USB drive. Keep `assets` beside `default.xex`.
3. Launch `Transfer360/default.xex` from Aurora or your existing homebrew launcher.

Use a dedicated Transfer360 folder. The app opens `updater.xex` when it needs to install an update.

## Optional companion for FTP, Google Drive and diagnostic uploads

Keep a companion if you use relayed FTP/FTPS, the Google Drive integration, or Xbox diagnostic TXT uploads. See [GOOGLE-DRIVE.md](GOOGLE-DRIVE.md) for OAuth setup.

1. In ZimaOS, use **+ → Install a customized app → Import → Docker Compose**.
2. Import the entire `ZimaOS/Transfer360-ZimaOS.yml` file and install it.
3. Open the Transfer360 tile, or visit `http://YOUR_ZIMAOS_IP:8100`.
4. Put the files you want to download in **`/DATA/Transfers`** on ZimaOS. Create the folder first if your custom-app importer requires the host folder to exist.
5. On Xbox, open **Settings → Companion** and enter the companion IP address. Select **Enter pairing code** and enter the six digits from the dashboard.
6. Select **Browse companion files** in **Settings → Companion** to return to an existing paired source.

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

3. Apply the updated custom-app definition and restart the companion. Press X on Xbox to refresh the browser. The new **Games** source appears at **Sources**; press B to return there if you are inside a source.

For more folders, add another read-only bind with a unique container `target`, then add one JSON object with a unique `id` and that matching `path` to the array. Choose any readable ZimaOS host folder, including a mounted disk's path. Create the host folder first if your importer requires it.

The separate `/DATA/AppData/transfer360` → `/data` mapping stores pairing and FTP settings. Keep that mapping when changing shared folders. Existing primary-share paths and pairing remain compatible; changing a source file or its root causes old partial downloads to be rejected rather than combined with different content.

## Add an FTP source

On the dashboard, choose **Add an FTP server**, enter its address, port, username, password and root folder, then choose **Test connection and save**. Explicit FTPS with certificate verification is available. Passive FTP is used. Refresh files from Xbox **Settings → Refresh files and storage** to see the new source.

FTP and FTPS sources are available in the companion browser. FTP credentials are stored in the companion's protected settings file and are not sent to the Xbox. Transfers are relayed; the companion does not store an extra copy of each downloaded file. SFTP over SSH and implicit FTPS are not implemented.

## Controller

| Control | Action |
|---|---|
| Left from the server pane, or LB | Focus the sidebar menu; LB also returns to the current page |
| Up / down in the sidebar | Select Connection, Browse, Transfers or Settings |
| A or Right in the sidebar | Open the selected page |
| D-pad or left stick | Move selection; deliberate stick movement with a dead zone and repeat delay |
| Left / right in Browse | Move between the sidebar, server pane and Xbox pane |
| A in Browse | Open the selected folder |
| X in Browse | Refresh both file panes and free space, keeping the selected file when it still exists |
| RB in the server pane | Queue the selected file or folder |
| Y in the Xbox storage pane | Use the open folder as the download destination |
| B in Browse | Go to the parent folder |
| A in Transfers | Pause a queued/active transfer, resume a paused transfer, or retry a failed one |
| X in Transfers | Cancel the selected transfer |
| Y in Transfers | Remove completed and canceled entries from the queue |
| Start in Transfers | Pause or resume the whole queue |
| Left / right in Settings | Move between columns |
| A on Accent color | Open the picker. Highlight a color with Up / Down and apply with A |
| X in Connection | Open SMB help |
| B in Connection or Settings | Return to the sidebar |
| Up / down in XBBM updates | Follow the visible vertical buttons |
| D-pad in XBBM reports | Move around the visible 2 × 2 button grid |
| B during update download | Cancel preparation; installed app stays intact |
| Back | Confirm return to the system dashboard |

Use **A** to select a key, **X** for Backspace, **Y** for Space, and **LB/RB** to move the cursor. **LT** switches to symbols. Click the left stick for Caps. **Back** switches between the full keyboard and number pad, and clicking the right stick shows or hides the password while you edit it. **Start** saves the field and **B** cancels.

The default destination is `Hdd1:\Transfers`, falling back to USB or app storage when needed. The folder is created on the first download. You can browse an existing folder in the right pane and press Y to use it instead. Existing destination files are never overwritten.

## Resume and limits

- Transfer progress shows bytes, percentage and speed. The UI, transfer, control and state/log-writing work use separate threads. File writes and GPU calls do not hold the shared UI-state lock.
- Interrupted or paused downloads use a small `T3_*.part` file and an identity sidecar in their destination folder. The app checks file size and timestamps before resuming over SMB and checks them again before finalizing. Companion downloads validate file identity and the returned byte range. Restarting the app reloads unfinished queue entries as paused, ready for a manual resume.
- Canceled transfers retain their partial data. Queue the same source and destination again to resume it. Remove the corresponding `T3_*.part` and `.part.id` files if you want to discard it or restart after the source changed. Clearing canceled rows does not delete partial data.
- FTP servers must support binary downloads and size queries. Resuming additionally requires modification timestamps and the FTP REST command. If those are unavailable, a fresh full download can still work, but an interrupted partial must be removed before retrying.
- Files over **4 GiB minus 1 byte** are skipped to fit the Xbox filesystem. Use split files or extracted folders for larger items. This app does not unpack ZIPs or install downloaded apps automatically.
- Filename components are made compatible with FATX and limited to 42 characters, with a deterministic suffix when changed. Names with characters the bundled font cannot display appear with replacement glyphs on screen. Source files are left untouched.
- Destination paths longer than 235 characters and conflicting queue destinations are skipped. The saved queue is limited to 10,000 entries; folder jobs are limited to 10,000 items and 32 directory levels. Clear finished entries before adding more if the queue is full. Shorten or split a folder if necessary.
- One transfer runs at a time per console. A companion accepts up to four simultaneous file streams.

## Logs and saved state

Xbox files, beside `default.xex`:

- `transfer360.log` and `transfer360.old.log`: network, storage and completion/failure messages. These remain local; XBBM sends only selected anonymous counters and fixed event names.
- `transfer360.cfg` and `.backup`: last-used and saved SMB addresses and usernames, any companion pairing key, destination, accent and XBBM preferences.
- `transfer360-queue.txt` and `.backup`: saved queue and recovery copy. Companion jobs include pairing keys. SMB jobs record the account and server address.

ZimaOS files:

- `/DATA/AppData/transfer360/settings.json`: paired-console key hashes and FTP source settings. Keep this data folder when reinstalling.
- `/DATA/AppData/transfer360/transfer360-bridge.log`: rotating companion log.
- `/DATA/Transfers`: files exposed to the Xbox through a read-only container mount. Change the shared folder's host `source` near the top of the YAML to share another folder instead. Optional extra folders have their own read-only bindings.

The optional companion uses **TCP 8100** for the dashboard and file relay.

## Included source and validation

`Source/Transfer360-Source.zip` contains the native client, companion, tests, asset generators, packaging scripts and build instructions. `VALIDATION.md` lists completed checks and the remaining physical-hardware tests. `Preview` images are rendered from the native UI's draw calls with sample data; they are not console screenshots or performance measurements.

Documentation used for the package format and transfer protocols:

- [libsmb2 client and Xbox 360 port](https://github.com/sahlberg/libsmb2/tree/libsmb2-7.0.0)
- [ZimaOS Compose and x-casaos reference](https://www.zimaspace.com/docs/developer/app-store-compose-x-casaos)
- [FTP extensions, RFC 3659](https://www.rfc-editor.org/info/rfc3659/)
- [HTTP semantics, RFC 9110](https://www.rfc-editor.org/info/rfc9110/)
