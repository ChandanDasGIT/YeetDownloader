#pragma once

#include <string>
#include <vector>

// Folder paths for the folder picker. UTF-8, "/" between folders on every
// platform ("C:/Users/me" on Windows); a trailing "/" is ignored.

struct FolderPlace
{
    std::string name; // shown: "home", "/", "C:", "Data (D:)"
    std::string path;
};

bool isRootFolder(const std::string &path);

// The folder above; a root gives itself.
std::string parentFolder(const std::string &path);

// The path bar: the root, then each folder down to this one.
std::vector<FolderPlace> pathParts(const std::string &path);

// Drives beyond the home folder. Linux: other disks and USB sticks mounted
// under /mnt, /media or /run/media. Windows: every ready drive.
std::vector<FolderPlace> otherDrives();
