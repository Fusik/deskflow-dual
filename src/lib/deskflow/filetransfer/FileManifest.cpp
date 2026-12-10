/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileManifest.h"

#include "deskflow/filetransfer/FileTransferTypes.h"

#include <charconv>

namespace deskflow::filetransfer {

namespace {

std::optional<uint64_t> toNumber(std::string_view text)
{
  uint64_t value = 0;
  const auto *end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(text.data(), end, value);
  if (ec != std::errc() || ptr != end || text.empty())
    return std::nullopt;
  return value;
}

bool isHexId(std::string_view id)
{
  if (id.size() != 32)
    return false;
  for (char c : id) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
      return false;
  }
  return true;
}

std::vector<std::string_view> splitLines(std::string_view text)
{
  std::vector<std::string_view> lines;
  size_t start = 0;
  while (start < text.size()) {
    const auto end = text.find('\n', start);
    if (end == std::string_view::npos) {
      lines.push_back(text.substr(start));
      break;
    }
    lines.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

std::optional<std::string_view> valueAfter(std::string_view line, std::string_view key)
{
  if (!line.starts_with(key) || line.size() <= key.size() || line[key.size()] != ' ')
    return std::nullopt;
  return line.substr(key.size() + 1);
}

} // namespace

bool isSafeRelativePath(std::string_view path)
{
  if (path.empty() || path.front() == '/' || path.back() == '/')
    return false;
  if (path.find('\\') != std::string_view::npos || path.find(':') != std::string_view::npos)
    return false;
  size_t start = 0;
  while (start <= path.size()) {
    const auto end = path.find('/', start);
    const auto part = path.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
    if (part.empty() || part == "." || part == "..")
      return false;
    if (end == std::string_view::npos)
      break;
    start = end + 1;
  }
  return true;
}

std::string serializeManifest(const FileManifest &manifest)
{
  std::string out = "DFMANIFEST 1\n";
  out += "id " + manifest.id + "\n";
  out += "total " + std::to_string(manifest.totalSize) + "\n";
  out += std::string("toolarge ") + (manifest.tooLarge ? "1" : "0") + "\n";
  for (const auto &entry : manifest.entries) {
    if (entry.isDir)
      out += "d " + entry.relPath + "\n";
    else
      out += "f " + std::to_string(entry.size) + " " + entry.relPath + "\n";
  }
  return out;
}

std::optional<FileManifest> parseManifest(std::string_view text)
{
  const auto lines = splitLines(text);
  if (lines.size() < 4 || lines[0] != "DFMANIFEST 1")
    return std::nullopt;

  FileManifest m;
  const auto id = valueAfter(lines[1], "id");
  const auto total = valueAfter(lines[2], "total");
  const auto tooLarge = valueAfter(lines[3], "toolarge");
  if (!id || !isHexId(*id) || !total || !tooLarge || (*tooLarge != "0" && *tooLarge != "1"))
    return std::nullopt;
  const auto totalValue = toNumber(*total);
  if (!totalValue)
    return std::nullopt;
  m.id = std::string(*id);
  m.totalSize = *totalValue;
  m.tooLarge = *tooLarge == "1";

  uint64_t sum = 0;
  for (size_t i = 4; i < lines.size(); ++i) {
    const auto line = lines[i];
    if (const auto dir = valueAfter(line, "d")) {
      if (!isSafeRelativePath(*dir))
        return std::nullopt;
      m.entries.push_back({std::string(*dir), 0, true});
    } else if (const auto file = valueAfter(line, "f")) {
      const auto space = file->find(' ');
      if (space == std::string_view::npos)
        return std::nullopt;
      const auto size = toNumber(file->substr(0, space));
      const auto rel = file->substr(space + 1);
      if (!size || !isSafeRelativePath(rel))
        return std::nullopt;
      sum += *size;
      m.entries.push_back({std::string(rel), *size, false});
    } else {
      return std::nullopt;
    }
  }

  if (!m.tooLarge && sum != m.totalSize)
    return std::nullopt;
  if (m.entries.size() > kMaxFileTransferEntries)
    return std::nullopt;
  return m;
}

} // namespace deskflow::filetransfer
