/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileSender.h"

#include "base/Log.h"

namespace deskflow::filetransfer {

FileSender::FileSender(Offer offer, SendFn send) : m_offer(std::move(offer)), m_send(std::move(send))
{
}

void FileSender::error(const std::string &text)
{
  LOG_WARN("file transfer: %s", text.c_str());
  m_in.close();
  m_done = true;
  m_send(ChunkType::Error, text);
}

void FileSender::sendNext()
{
  if (m_done)
    return;

  if (!m_open) {
    const auto &entries = m_offer.manifest.entries;
    while (m_index < entries.size() && entries[m_index].isDir)
      ++m_index;
    if (m_index >= entries.size()) {
      m_done = true;
      m_send(ChunkType::End, {});
      return;
    }
    const auto &entry = entries[m_index];
    m_in.open(m_offer.sources[m_index], std::ios::binary);
    if (!m_in) {
      error("cannot read " + entry.relPath);
      return;
    }
    m_open = true;
    m_remaining = entry.size;
    m_send(ChunkType::FileStart, std::to_string(entry.size) + " " + entry.relPath);
    if (m_remaining == 0) {
      m_in.close();
      m_open = false;
      ++m_index;
    }
    return;
  }

  std::string buffer(static_cast<size_t>(std::min<uint64_t>(kFileChunkBytes, m_remaining)), '\0');
  m_in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
  if (static_cast<size_t>(m_in.gcount()) != buffer.size()) {
    error("cannot read " + m_offer.manifest.entries[m_index].relPath);
    return;
  }
  m_remaining -= buffer.size();
  m_send(ChunkType::Data, buffer);
  if (m_remaining == 0) {
    m_in.close();
    m_open = false;
    ++m_index;
  }
}

} // namespace deskflow::filetransfer
