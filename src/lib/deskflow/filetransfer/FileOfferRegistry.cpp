/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileOfferRegistry.h"

#include "common/Settings.h"

#include "base/Log.h"

#include <random>

namespace fs = std::filesystem;

namespace deskflow::filetransfer {

uint64_t maxFileTransferBytes()
{
  const auto megabytes = Settings::value(Settings::FileTransfer::MaxMegabytes).toLongLong();
  return megabytes > 0 ? static_cast<uint64_t>(megabytes) * 1024 * 1024 : kMaxFileTransferBytes;
}

std::string randomOfferId()
{
  static const char *hex = "0123456789abcdef";
  std::random_device rd;
  std::string id;
  for (int i = 0; i < 32; ++i)
    id += hex[rd() % 16];
  return id;
}

FileOfferRegistry::FileOfferRegistry(std::function<std::string()> idGenerator)
    : m_idGenerator(idGenerator ? std::move(idGenerator) : randomOfferId)
{
}

FileOfferRegistry &FileOfferRegistry::instance()
{
  static FileOfferRegistry registry;
  return registry;
}

namespace {

//! Returns false when a limit was exceeded
bool addEntry(Offer &offer, FileEntry entry, const fs::path &source)
{
  offer.manifest.totalSize += entry.size;
  offer.manifest.entries.push_back(std::move(entry));
  offer.sources.push_back(source);
  return offer.manifest.totalSize <= maxFileTransferBytes() &&
         offer.manifest.entries.size() <= kMaxFileTransferEntries;
}

bool walk(Offer &offer, const fs::path &top)
{
  std::error_code ec;
  const auto name = pathToUtf8(top.filename());
  if (fs::is_directory(top, ec)) {
    if (!addEntry(offer, {name, 0, true}, {}))
      return false;
    for (auto it = fs::recursive_directory_iterator(top, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      const auto rel = name + "/" + genericUtf8(fs::relative(it->path(), top));
      if (it->is_directory(ec)) {
        if (!addEntry(offer, {rel, 0, true}, {}))
          return false;
      } else if (it->is_regular_file(ec)) {
        if (!addEntry(offer, {rel, it->file_size(ec), false}, it->path()))
          return false;
      }
    }
    return true;
  }
  if (fs::is_regular_file(top, ec))
    return addEntry(offer, {name, fs::file_size(top, ec), false}, top);
  LOG_WARN("file transfer: skipping missing path: %s", pathToUtf8(top).c_str());
  return true;
}

} // namespace

std::optional<FileManifest> describeFiles(const std::vector<std::string> &localPaths)
{
  Offer offer;
  for (const auto &path : localPaths) {
    if (!walk(offer, pathFromUtf8(path)))
      return std::nullopt;
  }
  return offer.manifest;
}

const FileManifest &FileOfferRegistry::createOffer(const std::vector<std::string> &localPaths)
{
  Offer offer;
  offer.localPaths = localPaths;
  for (const auto &path : localPaths) {
    if (!walk(offer, pathFromUtf8(path))) {
      offer.manifest.tooLarge = true;
      offer.manifest.entries.clear();
      offer.sources.clear();
      break;
    }
  }

  if (!m_offers.empty()) {
    const auto &last = m_offers.back();
    if (last.localPaths == offer.localPaths && last.manifest.entries == offer.manifest.entries &&
        last.manifest.totalSize == offer.manifest.totalSize && last.manifest.tooLarge == offer.manifest.tooLarge) {
      return last.manifest;
    }
  }

  offer.manifest.id = m_idGenerator();
  m_offers.push_back(std::move(offer));
  while (m_offers.size() > kMaxKeptOffers)
    m_offers.pop_front();
  return m_offers.back().manifest;
}

const Offer *FileOfferRegistry::find(const std::string &id) const
{
  for (const auto &offer : m_offers) {
    if (offer.manifest.id == id)
      return &offer;
  }
  return nullptr;
}

} // namespace deskflow::filetransfer
