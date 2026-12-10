/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileClipboardBridge.h"

#include "base/Log.h"
#include "deskflow/filetransfer/FileTransferTypes.h"

#include <algorithm>
#include <cctype>

namespace deskflow::filetransfer {

namespace {

using Format = IClipboard::Format;

std::vector<std::string> splitPaths(const std::string &text)
{
  std::vector<std::string> paths;
  size_t start = 0;
  while (start < text.size()) {
    auto end = text.find('\n', start);
    if (end == std::string::npos)
      end = text.size();
    if (end > start)
      paths.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return paths;
}

std::string lowerGeneric(const std::filesystem::path &path)
{
  auto text = genericUtf8(path.lexically_normal());
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
  return text;
}

//! Copies every format except Files from src to dst, then adds files (if not empty); src and dst are opened here
void copyWithFiles(const IClipboard &src, IClipboard &dst, const std::optional<std::string> &files)
{
  if (!src.open(src.getTime()))
    return;
  if (dst.open(src.getTime())) {
    dst.empty();
    for (int f = 0; f < static_cast<int>(Format::TotalFormats); ++f) {
      const auto format = static_cast<Format>(f);
      if (format != Format::Files && src.has(format))
        dst.add(format, src.get(format));
    }
    if (files && !files->empty())
      dst.add(Format::Files, *files);
    dst.close();
  }
  src.close();
}

} // namespace

bool isIncomingPath(const std::string &utf8Path)
{
  const auto root = lowerGeneric(incomingRoot()) + "/";
  return lowerGeneric(pathFromUtf8(utf8Path)).starts_with(root);
}

bool toWire(const IClipboard &local, IClipboard &wire, FileOfferRegistry &registry)
{
  std::optional<std::string> files;
  if (local.open(local.getTime())) {
    if (local.has(Format::Files))
      files = local.get(Format::Files);
    local.close();
  }

  if (files) {
    const auto paths = splitPaths(*files);
    const bool allIncoming = !paths.empty() && std::all_of(paths.begin(), paths.end(), isIncomingPath);
    if (allIncoming) {
      LOG_DEBUG("file transfer: clipboard holds received files, not sending them back");
      return false;
    }
    if (paths.empty()) {
      files.reset();
    } else {
      const auto &manifest = registry.createOffer(paths);
      LOG_DEBUG("file transfer: offering %zu entries, %llu bytes", manifest.entries.size(), manifest.totalSize);
      files = serializeManifest(manifest);
    }
  }
  copyWithFiles(local, wire, files);
  return true;
}

std::optional<FileManifest> fromWire(const IClipboard &wire, IClipboard &local)
{
  std::optional<FileManifest> manifest;
  if (wire.open(wire.getTime())) {
    if (wire.has(Format::Files)) {
      manifest = parseManifest(wire.get(Format::Files));
      if (!manifest)
        LOG_WARN("file transfer: ignoring invalid manifest");
    }
    wire.close();
  }
  copyWithFiles(wire, local, std::nullopt);
  return manifest;
}

bool hasSameFiles(const IClipboard &local, const FileManifest &manifest)
{
  if (manifest.tooLarge || manifest.entries.empty())
    return false;

  std::optional<std::string> files;
  if (local.open(local.getTime())) {
    if (local.has(Format::Files))
      files = local.get(Format::Files);
    local.close();
  }
  if (!files)
    return false;

  const auto current = describeFiles(splitPaths(*files));
  if (!current || current->totalSize != manifest.totalSize || current->entries.size() != manifest.entries.size())
    return false;

  auto byPath = [](const FileEntry &a, const FileEntry &b) { return a.relPath < b.relPath; };
  auto mine = current->entries;
  auto theirs = manifest.entries;
  std::sort(mine.begin(), mine.end(), byPath);
  std::sort(theirs.begin(), theirs.end(), byPath);
  return mine == theirs;
}

void setLocalFiles(IClipboard &local, const std::vector<std::string> &paths)
{
  std::string joined;
  for (const auto &path : paths) {
    if (!joined.empty())
      joined += "\n";
    joined += path;
  }
  if (local.open(0)) {
    local.empty();
    local.add(Format::Files, joined);
    local.close();
  }
}

} // namespace deskflow::filetransfer
