/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/filetransfer/FileOfferRegistry.h"
#include "deskflow/filetransfer/FileTransferTypes.h"

#include <fstream>
#include <functional>
#include <string>

namespace deskflow::filetransfer {

class FileSender
{
public:
  using SendFn = std::function<void(ChunkType, const std::string &)>;

  FileSender(Offer offer, SendFn send);

  //! Sends exactly one message; call again after the stream was flushed
  void sendNext();
  bool done() const
  {
    return m_done;
  }

private:
  void error(const std::string &text);

  Offer m_offer;
  SendFn m_send;
  size_t m_index = 0;
  std::ifstream m_in;
  bool m_open = false;
  uint64_t m_remaining = 0;
  bool m_done = false;
};

} // namespace deskflow::filetransfer
