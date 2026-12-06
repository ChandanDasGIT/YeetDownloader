#include "appUpdate.h"

#include "backend/common/sha256.h"

#include <algorithm>
#include <filesystem>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

// "2.0.10" -> {2, 0, 10}; empty if it isn't one
std::vector<long> parts(const std::string &version)
{
    std::vector<long> out;
    long value = -1;
    for (const char c : version) {
        if (c >= '0' && c <= '9') {
            value = (value < 0 ? 0 : value * 10) + (c - '0');
        } else if (c == '.' && value >= 0) {
            out.push_back(value);
            value = -1;
        } else {
            return {};
        }
    }
    if (value < 0)
        return {};
    out.push_back(value);
    return out;
}

bool endsWith(const std::string &text, const std::string &end)
{
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

bool writableFolder(const fs::path &folder)
{
#ifdef _WIN32
    (void)folder;
    return true;
#else
    return access(folder.c_str(), W_OK) == 0;
#endif
}

std::string windowsPath(std::string path)
{
    std::replace(path.begin(), path.end(), '/', '\\');
    return path;
}

} // namespace

const UpdateAsset *UpdateRelease::asset(const std::string &suffix) const
{
    for (const UpdateAsset &a : assets)
        if (endsWith(a.name, suffix))
            return &a;
    return nullptr;
}

std::string appUpdate::versionOfTag(const std::string &tag)
{
    const std::string text = !tag.empty() && (tag.front() == 'v' || tag.front() == 'V') ? tag.substr(1) : tag;
    return parts(text).empty() ? std::string() : text;
}

bool appUpdate::isNewer(const std::string &version, const std::string &running)
{
    std::vector<long> a = parts(version), b = parts(running);
    if (a.empty() || b.empty())
        return false;
    a.resize(std::max(a.size(), b.size()), 0);
    b.resize(a.size(), 0);
    return a > b;
}

std::string appUpdate::versionInAssetName(const std::string &name)
{
    const size_t start = name.find('-');
    if (start == std::string::npos)
        return {};
    const size_t end = name.find('-', start + 1);
    const std::string version = name.substr(start + 1, end == std::string::npos ? std::string::npos : end - start - 1);
    return parts(version).empty() ? std::string() : version;
}

std::string appUpdate::tarballFolder(const std::string &home)
{
    return (fs::u8path(home) / ".local" / "opt" / "YeetDownloader").generic_u8string();
}

InstallKind appUpdate::installKind(const std::string &appImage, const std::string &exeDir, const std::string &home)
{
    std::error_code ec;
    const fs::path dir = fs::u8path(exeDir).lexically_normal();
#ifdef _WIN32
    (void)appImage;
    (void)home;
    return fs::exists(dir / "unins000.exe", ec) ? InstallKind::WindowsSetup : InstallKind::None;
#else
    if (!appImage.empty()) {
        const fs::path file = fs::u8path(appImage);
        return fs::is_regular_file(file, ec) && writableFolder(file.parent_path()) ? InstallKind::AppImage
                                                                                   : InstallKind::None;
    }
    // (real paths: the home folder may be a link, e.g. /home -> /var/home)
    const fs::path tarballBin = fs::weakly_canonical(fs::u8path(tarballFolder(home)) / "usr" / "bin", ec);
    if (!ec && fs::weakly_canonical(dir, ec) == tarballBin && !ec)
        return InstallKind::Tarball;
    return InstallKind::None;
#endif
}

std::string appUpdate::assetSuffix(InstallKind kind)
{
    switch (kind) {
    case InstallKind::AppImage: return "-x86_64.AppImage";
    case InstallKind::Tarball: return "-linux-x86_64.tar.xz";
    case InstallKind::WindowsSetup: return "-setup-x64.exe";
    case InstallKind::None: break;
    }
    return {};
}

bool appUpdate::downloadComplete(const std::string &path, const UpdateAsset &asset)
{
    std::error_code ec;
    const auto size = fs::file_size(fs::u8path(path), ec);
    if (ec || asset.sha256.empty() || static_cast<long long>(size) != asset.size)
        return false;
    return sha256OfFile(path) == asset.sha256;
}

std::string appUpdate::replaceAppImage(const std::string &newFile, const std::string &appImage)
{
    const fs::path target = fs::u8path(appImage);
    const fs::path next = target.parent_path() / ".YeetDownloader-update.AppImage";
    std::error_code ec;
    fs::remove(next, ec);
    fs::copy_file(fs::u8path(newFile), next, ec);
    if (!ec)
        fs::permissions(next,
                        fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read
                            | fs::perms::others_exec,
                        ec);
    if (!ec)
        fs::rename(next, target, ec);
    if (ec) {
        std::error_code ignored;
        fs::remove(next, ignored);
        return "Couldn't replace the AppImage (" + target.u8string() + "): " + ec.message();
    }
    fs::remove(fs::u8path(newFile), ec);
    return {};
}

std::string appUpdate::findTarballInstaller(const std::string &unpackedFolder)
{
    std::error_code ec;
    for (fs::recursive_directory_iterator it(fs::u8path(unpackedFolder), ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename() == "install-app.sh" && it->is_regular_file(ec))
            return it->path().generic_u8string();
    return {};
}

std::string appUpdate::windowsInstallScript(long long pid, const std::string &setup, const std::string &exe)
{
    const std::string id = std::to_string(pid);
    const std::string setupPath = windowsPath(setup);
    std::string s;
    s += "@echo off\r\n";
    s += "chcp 65001 >nul\r\n";
    s += "rem YeetDownloader update: waits for the app to close, installs, starts it again\r\n";
    s += ":wait\r\n";
    s += "tasklist /FI \"PID eq " + id + "\" 2>nul | find \"" + id + "\" >nul && (timeout /t 1 /nobreak >nul & goto wait)\r\n";
    // The setup keeps the earlier choices (just me / everyone, the folder)
    s += "\"" + setupPath + "\" /SILENT /SUPPRESSMSGBOXES /NORESTART /NOCANCEL\r\n";
    s += "del \"" + setupPath + "\" >nul 2>&1\r\n";
    s += "start \"\" \"" + windowsPath(exe) + "\"\r\n";
    s += "(goto) 2>nul & del \"%~f0\"\r\n"; // the script removes itself
    return s;
}
