/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2015 - 2021 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "base/Log.h"
#include "deskflow/KeyboardLayoutManager.h"
#include "deskflow/ProtocolTypes.h"
#include "deskflow/ProtocolUtil.h"

#include "ClientProxy1_8.h"

ClientProxy1_8::ClientProxy1_8(
    const std::string &name, deskflow::IStream *adoptedStream, Server *server, IEventQueue *events
)
    : ClientProxy1_7(name, adoptedStream, server, events)
{
  synchronizeLanguages();

  namespace ft = deskflow::filetransfer;
  m_fileTransfer = std::make_unique<ft::FileTransferEndpoint>(
      events, getStream(), ft::FileOfferRegistry::instance(),
      [this](const std::string &id) { ProtocolUtil::writef(getStream(), kMsgDFileRequest, &id); },
      [this](ft::ChunkType type, const std::string &payload) {
        ProtocolUtil::writef(getStream(), kMsgDFileChunk, static_cast<uint8_t>(type), &payload);
      }
  );
}

ClientProxy1_8::~ClientProxy1_8()
{
  m_fileTransfer.reset();
}

void ClientProxy1_8::receiveFiles(
    const deskflow::filetransfer::FileManifest &manifest,
    deskflow::filetransfer::FileTransferEndpoint::CompletedFn onCompleted
)
{
  m_fileTransfer->startReceive(manifest, std::move(onCompleted));
}

bool ClientProxy1_8::parseMessage(const uint8_t *code)
{
  if (memcmp(code, kMsgDFileRequest, 4) == 0) {
    std::string id;
    ProtocolUtil::readf(getStream(), kMsgDFileRequest + 4, &id);
    m_fileTransfer->onRequest(id);
    return true;
  }
  if (memcmp(code, kMsgDFileChunk, 4) == 0) {
    uint8_t type = 0;
    std::string payload;
    ProtocolUtil::readf(getStream(), kMsgDFileChunk + 4, &type, &payload);
    m_fileTransfer->onChunk(static_cast<deskflow::filetransfer::ChunkType>(type), payload);
    return true;
  }
  return ClientProxy1_7::parseMessage(code);
}

void ClientProxy1_8::synchronizeLanguages() const
{
  deskflow::KeyboardLayoutManager layoutManager;
  auto localLayouts = layoutManager.getSerializedLocalLayouts();
  if (!localLayouts.empty()) {
    LOG_VERBOSE("send server languages to the client: %s", localLayouts.c_str());
    ProtocolUtil::writef(getStream(), kMsgDLanguageSynchronisation, &localLayouts);
  } else {
    LOG_ERR("failed to read server languages");
  }
}

void ClientProxy1_8::keyDown(KeyID key, KeyModifierMask mask, KeyButton button, const std::string &language)
{
  LOG_VERBOSE(
      "send key down to \"%s\" id=%d, mask=0x%04x, button=0x%04x, layout=%s", getName().c_str(), key, mask, button,
      language.c_str()
  );
  ProtocolUtil::writef(getStream(), kMsgDKeyDown, key, mask, button, &language);
}

void ClientProxy1_8::keyRepeat(
    KeyID key, KeyModifierMask mask, int32_t count, KeyButton button, const std::string &language
)
{
  LOG_VERBOSE(
      "send key repeat to \"%s\" id=%d, mask=0x%04x, count=%d, button=0x%04x, layout=%s", getName().c_str(), key, mask,
      count, button, language.c_str()
  );
  ProtocolUtil::writef(getStream(), kMsgDKeyRepeat, key, mask, count, button, &language);
}
