/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace deskflow::filetransfer {

struct FileEntry
{
  std::string relPath; //!< '/' separated, safe relative path
  uint64_t size = 0;
  bool isDir = false;
  bool operator==(const FileEntry &) const = default;
};

struct FileManifest
{
  std::string id; //!< 32 lowercase hex chars
  uint64_t totalSize = 0;
  bool tooLarge = false;
  std::vector<FileEntry> entries;
};

std::string serializeManifest(const FileManifest &manifest);
std::optional<FileManifest> parseManifest(std::string_view text);

//! Relative path that cannot escape the receive folder: no '..', '.', empty parts, '\\', ':' or leading '/'
bool isSafeRelativePath(std::string_view path);

} // namespace deskflow::filetransfer
