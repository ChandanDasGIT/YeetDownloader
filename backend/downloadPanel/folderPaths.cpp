#include "folderPaths.h"

#include <algorithm>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#else
#include <fstream>
#include <sstream>
#endif

namespace fs = std::filesystem;

namespace {

// Normal form, without a trailing "/" (except on a root)
fs::path clean(const std::string &path)
{
    fs::path p = fs::u8path(path).lexically_normal();
    if (!p.has_filename() && p.has_relative_path())
        p = p.parent_path();
    return p;
}

#ifndef _WIN32
// /proc/self/mounts writes a space as \040, a tab as \011 and so on
std::string unescapeMount(const std::string &field)
{
    std::string out;
    for (size_t i = 0; i < field.size(); ++i) {
        if (field[i] == '\\' && i + 3 < field.size()
            && std::all_of(field.begin() + i + 1, field.begin() + i + 4, [](char c) { return c >= '0' && c <= '7'; })) {
            out += static_cast<char>((field[i + 1] - '0') * 64 + (field[i + 2] - '0') * 8 + (field[i + 3] - '0'));
            i += 3;
        } else {
            out += field[i];
        }
    }
    return out;
}
#endif

} // namespace

bool isRootFolder(const std::string &path)
{
    return clean(path).relative_path().empty();
}

std::string parentFolder(const std::string &path)
{
    const fs::path p = clean(path);
    return (p.relative_path().empty() ? p : p.parent_path()).generic_u8string();
}

std::vector<FolderPlace> pathParts(const std::string &path)
{
    const fs::path p = clean(path);
    std::vector<FolderPlace> parts;
    fs::path walked = p.root_path();
    if (walked.empty())
        return parts;
    const std::string rootName = p.root_name().generic_u8string();
    parts.push_back({rootName.empty() ? walked.generic_u8string() : rootName, walked.generic_u8string()});
    for (const fs::path &part : p.relative_path()) {
        if (part.empty())
            continue;
        walked /= part;
        parts.push_back({part.u8string(), walked.generic_u8string()});
    }
    return parts;
}

std::vector<FolderPlace> otherDrives()
{
    std::vector<FolderPlace> drives;
#ifdef _WIN32
    wchar_t roots[512];
    const DWORD length = GetLogicalDriveStringsW(512, roots);
    if (length == 0 || length > 512)
        return drives;
    for (const wchar_t *root = roots; *root; root += wcslen(root) + 1) {
        wchar_t label[MAX_PATH + 1] = {};
        // Fails for a drive that isn't ready (an empty card reader): left out
        if (!GetVolumeInformationW(root, label, MAX_PATH + 1, nullptr, nullptr, nullptr, nullptr, 0))
            continue;
        const std::string letter = fs::path(std::wstring(root, 2)).u8string(); // "C:"
        const std::string name = fs::path(std::wstring(label)).u8string();
        drives.push_back({name.empty() ? letter : name + " (" + letter + ")", letter + "/"});
    }
#else
    std::ifstream mounts("/proc/self/mounts");
    std::string line;
    while (std::getline(mounts, line)) {
        std::istringstream fields(line);
        std::string device, mountPoint;
        if (!(fields >> device >> mountPoint))
            continue;
        mountPoint = unescapeMount(mountPoint);
        // The system's own mounts are left out
        const bool extra = mountPoint.rfind("/mnt/", 0) == 0 || mountPoint.rfind("/media/", 0) == 0
                           || mountPoint.rfind("/run/media/", 0) == 0;
        const bool seen = std::any_of(drives.begin(), drives.end(), [&](const FolderPlace &d) { return d.path == mountPoint; });
        if (extra && !seen)
            drives.push_back({fs::u8path(mountPoint).filename().u8string(), mountPoint});
    }
#endif
    return drives;
}
