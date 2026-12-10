/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace deskflow::filetransfer {

//! default limit; the user sets it in the preferences (fileTransfer/maxMegabytes)
inline constexpr uint64_t kMaxFileTransferBytes = 100ull * 1024 * 1024;

//! Limit for one copy from the settings, in bytes; each computer applies its own when sending and receiving
uint64_t maxFileTransferBytes();
inline constexpr size_t kMaxFileTransferEntries = 10000;
inline constexpr size_t kFileChunkBytes = 64 * 1024;
inline constexpr double kReceiveTimeoutSeconds = 15.0;
inline constexpr size_t kMaxKeptOffers = 4;

enum class ChunkType : uint8_t
{
  FileStart = 1,
  Data = 2,
  End = 3,
  Error = 4
};

inline std::filesystem::path pathFromUtf8(const std::string &utf8)
{
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

inline std::string pathToUtf8(const std::filesystem::path &path)
{
  const auto u8 = path.u8string();
  return std::string(u8.begin(), u8.end());
}

//! UTF-8 path with '/' separators
inline std::string genericUtf8(const std::filesystem::path &path)
{
  const auto u8 = path.generic_u8string();
  return std::string(u8.begin(), u8.end());
}

inline std::filesystem::path incomingRoot()
{
  return std::filesystem::temp_directory_path() / "Deskflow" / "incoming";
}

} // namespace deskflow::filetransfer
