#pragma once

#include <string>
#include <vector>

// The app's own updates: which release file fits this copy, whether a download
// is the real one, and the steps that put it in place. Paths are UTF-8.

struct UpdateAsset
{
    std::string name;
    std::string url;
    long long size = 0;
    std::string sha256; // from GitHub's digest; "" = unknown, never installed
};

struct UpdateRelease
{
    std::string version; // "2.0.3" (from the tag "v2.0.3")
    std::string pageUrl; // the release's page, to download it by hand
    std::string notes;   // what's new (Markdown)
    std::vector<UpdateAsset> assets;

    // The file whose name ends with `suffix`; nullptr if there is none.
    const UpdateAsset *asset(const std::string &suffix) const;
};

// How this copy was installed, which decides how it updates.
enum class InstallKind {
    None,         // built from source (install.sh) or elsewhere: only told about updates
    AppImage,     // the AppImage file is swapped
    Tarball,      // ~/.local/opt/YeetDownloader: the new tarball's install-app.sh runs
    WindowsSetup, // the new setup runs once the app has closed
};

namespace appUpdate {

std::string versionOfTag(const std::string &tag);                     // "v2.0.3" -> "2.0.3"; "" if not a version
bool isNewer(const std::string &version, const std::string &running); // 2.0.10 > 2.0.9, 2.1 == 2.1.0

// appImage: $APPIMAGE (set when running from one); exeDir: the program's folder; home: the home folder.
InstallKind installKind(const std::string &appImage, const std::string &exeDir, const std::string &home);
std::string assetSuffix(InstallKind kind); // "" for None

// "YeetDownloader-2.0.3-x86_64.AppImage" (or its ".part") -> "2.0.3"; "" if none
std::string versionInAssetName(const std::string &name);

// The tarball copy's folder (~/.local/opt/YeetDownloader).
std::string tarballFolder(const std::string &home);

// The file has the asset's size and SHA-256 (and the asset has a SHA-256).
bool downloadComplete(const std::string &path, const UpdateAsset &asset);

// Puts newFile in the place of the AppImage in one step (a copy next to it,
// then renamed over it). "" when done, else what went wrong.
std::string replaceAppImage(const std::string &newFile, const std::string &appImage);

// install-app.sh inside the unpacked tarball; "" if it isn't there.
std::string findTarballInstaller(const std::string &unpackedFolder);

// A cmd script that waits for process `pid` to end, runs `setup` silently,
// starts `exe` again and deletes itself (and the setup).
std::string windowsInstallScript(long long pid, const std::string &setup, const std::string &exe);

} // namespace appUpdate
