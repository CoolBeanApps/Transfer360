// Runs on the update worker. The companion worker is independent of this path.
#include "github_release.h"
#include "github_https.h"
#include "update_platform.h"

static volatile LONG launchInstaller = 0;
enum UpdateTask { NoUpdateTask, CheckGitHub, InstallGitHub };
static UpdateTask pendingUpdate = NoUpdateTask;
static std::vector<GitHub::Asset> githubCatalog;

static void queueGitHubCheck() {
    Lock lock(modelLock);
    if (model.updateState == 1 || model.updateDialog) return;
    InterlockedExchange(&cancelUpdate, 0);
    githubCatalog.clear();
    model.updateVersion.clear();
    model.xbbm.notes.clear();
    model.xbbm.history.clear();
    model.updateState = 1;
    model.updateProgress = "Connecting directly to GitHub...";
    pendingUpdate = CheckGitHub;
}

static void queueGitHubInstall() {
    Lock lock(modelLock);
    if (model.updateDialog != 1 || model.updateState != 3) return;
    InterlockedExchange(&cancelUpdate, 0);
    model.updateDialog = 2;
    model.xbbm.working = true;
    model.xbbm.focus = 5;
    model.updateProgress = "Connecting to GitHub for the download...";
    pendingUpdate = InstallGitHub;
}

static void cancelGitHubDownload() {
    Lock lock(modelLock);
    if (model.updateDialog != 2) return;
    InterlockedExchange(&cancelUpdate, 1);
    model.updateProgress = "Canceling update download...";
}

static void githubProgress(unsigned completed, unsigned expected) {
    if (cancelUpdate || quitting) throw UpdateCanceled();
    if (completed && expected) {
        const std::string text = "Downloading from GitHub: " + num((U64)completed * 100 / expected) + "%";
        Lock lock(modelLock);
        if (!cancelUpdate) model.updateProgress = text;
    }
}

static void checkXbbmUpdates() {
    bool developer;
    { Lock lock(modelLock); developer = model.xbbm.channel != 0; }
    const std::string repository = xbbmConfig.repository;
    std::string reply;
    GitHub::get(GitHub::catalogUrl(repository), GitHub::MaxCatalogBytes, 0, reply, githubProgress);
    std::vector<GitHub::Asset> catalog = GitHub::readCatalog(reply, repository, developer);
    const std::string installed = TRANSFER360_VERSION;
    const bool changedChannel = (installed.find('-') != std::string::npos) != developer;
    const GitHub::Asset* available = NULL;
    std::vector<XBBM::Release> history;
    for (size_t i = 0; i < catalog.size(); ++i) {
        const GitHub::Asset& release = catalog[i];
        const int order = GitHub::compareVersions(release.version, installed);
        if (!available && (order > 0 || (changedChannel && order != 0))) {
            available = &release;
        } else if (order != 0 && (order < 0 || changedChannel) && history.size() < 12) {
            XBBM::Release row;
            row.version = release.version;
            row.notes = release.notes;
            history.push_back(row);
        }
    }
    const std::string version = available ? available->version : "";
    const std::string notes = available ? available->notes : catalog.empty() ? "" : catalog[0].notes;
    {
        Lock lock(modelLock);
        githubCatalog.swap(catalog);
        model.updateVersion = version;
        model.updateState = version.empty() ? 2 : 3;
        model.xbbm.notes = notes;
        model.xbbm.history.swap(history);
        model.updateProgress = version.empty() ? "No newer compatible release in this channel." : "Ready to download directly from GitHub.";
    }
    logText(version.empty() ? "Transfer360 is up to date." : "GitHub update available: " + version);
}

static void downloadUpdate() {
    GitHub::Asset selected;
    bool wasPaused;
    {
        Lock lock(modelLock);
        for (size_t i = 0; i < githubCatalog.size(); ++i) {
            if (githubCatalog[i].version == model.updateVersion) {
                selected = githubCatalog[i];
                break;
            }
        }
        wasPaused = model.pauseAll;
        model.pauseAll = true;
        saveLocked();
    }
    NativeUpdateFS fs;
    bool manifestReady = false;
    try {
        githubProgress(0, 0);
        if (!selected.size) throw std::runtime_error("Check GitHub for the selected version first");
        if (fs.has("update-stage/transaction.txt")) throw std::runtime_error("Restart Transfer360 to recover the previous installation");
        if (!fs.has("updater.xex")) throw std::runtime_error("The Xbox installer is missing. Copy the complete Transfer360 package");
        const std::string helper = fs.read("updater.xex");
        if (helper.compare(0, 4, "XEX2") != 0) throw std::runtime_error("The Xbox installer is damaged. Copy the complete Transfer360 package");
        fs.remove("update-stage/manifest.txt");
        std::string zip;
        GitHub::get(selected.url, GitHub::MaxArchiveBytes, selected.size, zip, githubProgress);
        githubProgress(0, 0);
        { Lock lock(modelLock); model.updateProgress = "Verifying the GitHub download..."; }
        if (zip.size() != selected.size || sha256(zip) != selected.digest) {
            throw std::runtime_error("The downloaded ZIP did not match GitHub's checksum");
        }
        const GitHub::Archive archive(zip, selected.version);
        U64 needed = (U64)helper.size() + archive.unpackedSize() + archive.largestFile() + 4 * 1024 * 1024;
        for (unsigned i = 0; i < 6; ++i) {
            if (fs.has(updateFiles[i])) needed += fs.read(updateFiles[i]).size();
        }
        ULARGE_INTEGER free, total, left;
        if (!GetDiskFreeSpaceEx("D:\\", &free, &total, &left) || free.QuadPart < needed) {
            throw std::runtime_error("Not enough space beside the app for the update and backup");
        }
        std::string manifest = "TRANSFER360_UPDATE_V1\t" + selected.version + "\n";
        for (unsigned i = 0; i < 6; ++i) {
            githubProgress(0, 0);
            { Lock lock(modelLock); model.updateProgress = "Preparing file " + num(i + 1) + " of 6..."; }
            const std::string file = archive.extract(i);
            const std::string path = updateFiles[i];
            fs.put("update-stage/" + path, file);
            manifest += path + "\t" + num((U64)file.size()) + "\t" + sha256(file) + "\n";
        }
        githubProgress(0, 0);
        fs.put("install.xex", helper);
        fs.put("update-stage/manifest.txt", manifest);
        manifestReady = true;
        {
            Lock lock(modelLock);
            githubProgress(0, 0);
            model.updateDialog = 3;
            model.updateProgress = "Update verified. Saving transfers and starting the installer...";
            saveLocked();
            InterlockedExchange(&launchInstaller, 1);
        }
        logText("Update verified. Starting the installer.");
    } catch (...) {
        if (manifestReady) {
            try { fs.remove("update-stage/manifest.txt"); } catch (const std::exception&) {}
        }
        Lock lock(modelLock);
        model.pauseAll = wasPaused;
        model.xbbm.working = false;
        model.updateDialog = cancelUpdate || quitting ? 0 : 4;
        saveLocked();
        throw;
    }
}

static bool runPendingUpdate() {
    UpdateTask task;
    { Lock lock(modelLock); task = pendingUpdate; pendingUpdate = NoUpdateTask; }
    if (task == NoUpdateTask) return false;
    try {
        if (task == CheckGitHub) checkXbbmUpdates();
        else downloadUpdate();
    } catch (const std::exception& error) {
        const std::string message = cancelUpdate ? "Update download canceled." : std::string("Error: ") + error.what();
        {
            Lock lock(modelLock);
            if (task == CheckGitHub) model.updateState = 4;
            model.updateProgress = message;
        }
        logText(message);
    }
    return true;
}

static DWORD WINAPI updateWorker(void*) {
    while (!quitting) if (!runPendingUpdate()) Sleep(40);
    return 0;
}
