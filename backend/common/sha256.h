#pragma once

#include <string>

// SHA-256 (FIPS 180-4) as lowercase hex.
std::string sha256Hex(const std::string &data);

// Of a file (UTF-8 path), read in pieces; "" if it can't be read.
std::string sha256OfFile(const std::string &path);
