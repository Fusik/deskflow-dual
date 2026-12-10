/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/filetransfer/FileManifest.h"
#include "deskflow/filetransfer/FileTransferTypes.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace deskflow::filetransfer {

class FileReceiver
{
public:
  enum class State
  {
    Receiving,
    Completed,
    Failed
  };

  FileReceiver(FileManifest manifest, std::filesystem::path folder);
  ~FileReceiver();

  //! Creates the folder and all directories of the manifest
  bool begin();
  void onChunk(ChunkType type, std::string_view payload);
  //! Stops, deletes the folder; no-op after Completed
  void abort(const std::string &reason);

  State state() const
  {
    return m_state;
  }
  const std::string &error() const
  {
    return m_error;
  }
  const FileManifest &manifest() const
  {
    return m_manifest;
  }
  uint64_t receivedBytes() const
  {
    return m_received;
  }
  //! Absolute UTF-8 paths of the top level items, for the local clipboard
  std::vector<std::string> topLevelPaths() const;

private:
  void fail(const std::string &reason);
  void startFile(std::string_view payload);
  void writeData(std::string_view payload);
  void finish();

  FileManifest m_manifest;
  std::filesystem::path m_folder;
  std::map<std::string, uint64_t> m_expected; //!< files not yet started
  std::ofstream m_out;
  std::string m_current;
  uint64_t m_remaining = 0;
  uint64_t m_received = 0;
  State m_state = State::Receiving;
  std::string m_error;
};

//! Deletes subfolders of root older than maxAge, except keepId
void cleanupOldIncoming(const std::filesystem::path &root, std::chrono::hours maxAge, const std::string &keepId);

} // namespace deskflow::filetransfer
