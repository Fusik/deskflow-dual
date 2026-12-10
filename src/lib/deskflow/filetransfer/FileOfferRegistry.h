/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/filetransfer/FileManifest.h"
#include "deskflow/filetransfer/FileTransferTypes.h"

#include <deque>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace deskflow::filetransfer {

struct Offer
{
  FileManifest manifest;
  std::vector<std::filesystem::path> sources; //!< same index as manifest.entries; empty for folders
  std::vector<std::string> localPaths;        //!< selection the offer was made from
};

std::string randomOfferId();

//! Entries and total size of a local selection, without an id; nothing if it is too large or unreadable
std::optional<FileManifest> describeFiles(const std::vector<std::string> &localPaths);

class FileOfferRegistry
{
public:
  explicit FileOfferRegistry(std::function<std::string()> idGenerator = {});

  //! Builds an offer from the local selection; reuses the latest offer's id if nothing changed
  const FileManifest &createOffer(const std::vector<std::string> &localPaths);
  const Offer *find(const std::string &id) const;

  //! Process wide registry used by the client and the server
  static FileOfferRegistry &instance();

private:
  std::function<std::string()> m_idGenerator;
  std::deque<Offer> m_offers;
};

} // namespace deskflow::filetransfer
