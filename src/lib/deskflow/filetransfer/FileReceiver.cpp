/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileReceiver.h"

#include "base/Log.h"

#include <charconv>

namespace fs = std::filesystem;

namespace deskflow::filetransfer {

FileReceiver::FileReceiver(FileManifest manifest, fs::path folder)
    : m_manifest(std::move(manifest)),
      m_folder(std::move(folder))
{
  for (const auto &entry : m_manifest.entries) {
    if (!entry.isDir)
      m_expected[entry.relPath] = entry.size;
  }
}

FileReceiver::~FileReceiver()
{
  if (m_state == State::Receiving)
    abort("receiver destroyed");
}

bool FileReceiver::begin()
{
  std::error_code ec;
  fs::remove_all(m_folder, ec);
  fs::create_directories(m_folder, ec);
  for (const auto &entry : m_manifest.entries) {
    if (entry.isDir)
      fs::create_directories(m_folder / pathFromUtf8(entry.relPath), ec);
  }
  if (ec) {
    fail("cannot create folder: " + ec.message());
    return false;
  }
  return true;
}

void FileReceiver::onChunk(ChunkType type, std::string_view payload)
{
  if (m_state != State::Receiving)
    return;
  switch (type) {
  case ChunkType::FileStart:
    startFile(payload);
    break;
  case ChunkType::Data:
    writeData(payload);
    break;
  case ChunkType::End:
    finish();
    break;
  case ChunkType::Error:
    fail(std::string(payload));
    break;
  default:
    fail("unknown chunk type");
  }
}

void FileReceiver::startFile(std::string_view payload)
{
  if (m_remaining != 0) {
    fail("previous file incomplete: " + m_current);
    return;
  }
  m_out.close();
  const auto space = payload.find(' ');
  if (space == std::string_view::npos) {
    fail("bad file header");
    return;
  }
  uint64_t size = 0;
  const auto sizeText = payload.substr(0, space);
  const auto [ptr, ec] = std::from_chars(sizeText.data(), sizeText.data() + sizeText.size(), size);
  const std::string rel(payload.substr(space + 1));
  const auto it = m_expected.find(rel);
  if (ec != std::errc() || !isSafeRelativePath(rel) || it == m_expected.end() || it->second != size) {
    LOG_WARN("file transfer: rejected file header: %s", std::string(payload).c_str());
    fail("unexpected file: " + rel);
    return;
  }
  m_expected.erase(it);
  m_current = rel;
  m_remaining = size;
  m_out.open(m_folder / pathFromUtf8(rel), std::ios::binary | std::ios::trunc);
  if (!m_out) {
    fail("cannot write: " + rel);
  }
}

void FileReceiver::writeData(std::string_view payload)
{
  if (!m_out.is_open() || payload.size() > m_remaining) {
    fail("unexpected data");
    return;
  }
  m_out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
  if (!m_out) {
    fail("cannot write: " + m_current);
    return;
  }
  m_remaining -= payload.size();
  m_received += payload.size();
  if (m_remaining == 0)
    m_out.close();
}

void FileReceiver::finish()
{
  if (m_remaining != 0 || !m_expected.empty()) {
    fail("transfer ended early");
    return;
  }
  m_out.close();
  m_state = State::Completed;
}

void FileReceiver::abort(const std::string &reason)
{
  if (m_state == State::Receiving)
    fail(reason);
}

void FileReceiver::fail(const std::string &reason)
{
  m_state = State::Failed;
  m_error = reason;
  m_out.close();
  std::error_code ec;
  fs::remove_all(m_folder, ec);
  LOG_WARN("file transfer failed: %s", reason.c_str());
}

std::vector<std::string> FileReceiver::topLevelPaths() const
{
  std::set<std::string> tops;
  for (const auto &entry : m_manifest.entries)
    tops.insert(entry.relPath.substr(0, entry.relPath.find('/')));
  std::vector<std::string> out;
  for (const auto &top : tops)
    out.push_back(pathToUtf8(m_folder / pathFromUtf8(top)));
  return out;
}

void cleanupOldIncoming(const fs::path &root, std::chrono::hours maxAge, const std::string &keepId)
{
  std::error_code ec;
  if (!fs::is_directory(root, ec))
    return;
  const auto limit = fs::file_time_type::clock::now() - maxAge;
  for (const auto &entry : fs::directory_iterator(root, ec)) {
    if (!entry.is_directory(ec) || pathToUtf8(entry.path().filename()) == keepId)
      continue;
    if (entry.last_write_time(ec) < limit)
      fs::remove_all(entry.path(), ec);
  }
}

} // namespace deskflow::filetransfer
