/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileTransferEndpoint.h"

#include "base/IEventQueue.h"
#include "base/Log.h"
#include "deskflow/ipc/CoreIpc.h"
#include "io/IStream.h"

#include <algorithm>

namespace deskflow::filetransfer {

FileTransferEndpoint::FileTransferEndpoint(
    IEventQueue *events, deskflow::IStream *stream, FileOfferRegistry &registry, RequestFn sendRequest,
    ChunkFn sendChunk, NotifyFn notify
)
    : m_events(events),
      m_stream(stream),
      m_registry(registry),
      m_sendRequest(std::move(sendRequest)),
      m_sendChunk(std::move(sendChunk)),
      m_notify(notify ? std::move(notify) : [](const QString &text) { ipcSendToClient("fileTransfer", text); })
{
  if (m_events && m_stream) {
    m_events->addHandler(EventTypes::StreamOutputFlushed, m_stream->getEventTarget(), [this](const auto &) {
      onFlushed();
    });
  }
}

FileTransferEndpoint::~FileTransferEndpoint()
{
  stopTimeout();
  deleteTimer(m_paceTimer);
  deleteTimer(m_stalePaceTimer);
  if (m_events && m_stream)
    m_events->removeHandler(EventTypes::StreamOutputFlushed, m_stream->getEventTarget());
  if (m_receiver)
    m_receiver->abort("connection closed");
}

bool FileTransferEndpoint::isReceiving() const
{
  return m_receiver && m_receiver->state() == FileReceiver::State::Receiving;
}

void FileTransferEndpoint::notify(const QString &state, const FileManifest &manifest, const QString &text)
{
  qsizetype files = 0;
  for (const auto &entry : manifest.entries)
    files += entry.isDir ? 0 : 1;
  m_notify(QStringLiteral("%1|%2|%3|%4").arg(state).arg(files).arg(manifest.totalSize).arg(text));
}

void FileTransferEndpoint::startReceive(const FileManifest &manifest, CompletedFn onCompleted)
{
  if (isReceiving() && m_receiver->manifest().id == manifest.id) {
    LOG_DEBUG("file transfer: offer %s already downloading", manifest.id.c_str());
    if (onCompleted)
      m_onCompleted.push_back(std::move(onCompleted));
    return;
  }

  if (!manifest.tooLarge && manifest.id == m_lastCompletedId) {
    std::error_code ec;
    const bool stillThere = std::all_of(
        m_lastCompletedPaths.begin(), m_lastCompletedPaths.end(),
        [&ec](const std::string &path) { return std::filesystem::exists(pathFromUtf8(path), ec); }
    );
    if (stillThere) {
      LOG_DEBUG("file transfer: offer %s already received, reusing files", manifest.id.c_str());
      if (onCompleted)
        onCompleted(m_lastCompletedPaths);
      return;
    }
  }

  if (m_receiver) {
    m_receiver->abort("replaced by a newer copy");
    m_receiver.reset();
  }
  stopTimeout();

  // the sender sets tooLarge, but a faulty or hostile sender could claim any size: check it here too
  if (manifest.tooLarge || manifest.totalSize > maxFileTransferBytes()) {
    notify(QStringLiteral("tooLarge"), manifest);
    return;
  }

  cleanupOldIncoming(m_incoming, std::chrono::hours(24), manifest.id);
  m_receiver = std::make_unique<FileReceiver>(manifest, m_incoming / manifest.id);
  if (!m_receiver->begin()) {
    notify(QStringLiteral("failed"), manifest, QString::fromStdString(m_receiver->error()));
    m_receiver.reset();
    return;
  }
  m_onCompleted.clear();
  if (onCompleted)
    m_onCompleted.push_back(std::move(onCompleted));
  notify(QStringLiteral("started"), manifest);
  restartTimeout();
  m_sendRequest(manifest.id);
}

void FileTransferEndpoint::onRequest(const std::string &id)
{
  const auto *offer = m_registry.find(id);
  if (offer == nullptr) {
    LOG_WARN("file transfer: request for unknown offer %s", id.c_str());
    m_sendChunk(ChunkType::Error, "unknown offer");
    return;
  }
  LOG_INFO("file transfer: sending %zu entries", offer->manifest.entries.size());
  m_sender = std::make_unique<FileSender>(*offer, m_sendChunk);
  m_sender->sendNext();
}

void FileTransferEndpoint::onFlushed()
{
  if (!m_sender || m_sender->done())
    return;
  if (!m_events) {
    m_sender->sendNext();
    return;
  }
  schedulePacedSend();
}

void FileTransferEndpoint::schedulePacedSend()
{
  if (m_paceTimer)
    return;
  deleteTimer(m_stalePaceTimer);
  m_paceTimer = m_events->newOneShotTimer(0.0, nullptr);
  m_events->addHandler(EventTypes::Timer, m_paceTimer, [this](const auto &) {
    m_stalePaceTimer = m_paceTimer;
    m_paceTimer = nullptr;
    if (m_sender && !m_sender->done())
      m_sender->sendNext();
  });
}

void FileTransferEndpoint::deleteTimer(EventQueueTimer *&timer)
{
  if (m_events && timer) {
    m_events->removeHandler(EventTypes::Timer, timer);
    m_events->deleteTimer(timer);
  }
  timer = nullptr;
}

void FileTransferEndpoint::onChunk(ChunkType type, std::string_view payload)
{
  if (!isReceiving())
    return;
  m_receiver->onChunk(type, payload);
  if (m_receiver->state() == FileReceiver::State::Receiving) {
    restartTimeout();
    return;
  }
  finishReceive();
}

void FileTransferEndpoint::finishReceive()
{
  stopTimeout();
  auto receiver = std::move(m_receiver);
  auto onCompleted = std::move(m_onCompleted);
  if (receiver->state() == FileReceiver::State::Completed) {
    LOG_INFO("file transfer: received %llu bytes", receiver->receivedBytes());
    notify(QStringLiteral("done"), receiver->manifest());
    m_lastCompletedId = receiver->manifest().id;
    m_lastCompletedPaths = receiver->topLevelPaths();
    for (const auto &callback : onCompleted)
      callback(m_lastCompletedPaths);
  } else {
    notify(QStringLiteral("failed"), receiver->manifest(), QString::fromStdString(receiver->error()));
  }
}

void FileTransferEndpoint::restartTimeout()
{
  if (!m_events)
    return;
  stopTimeout();
  m_timer = m_events->newOneShotTimer(kReceiveTimeoutSeconds, nullptr);
  m_events->addHandler(EventTypes::Timer, m_timer, [this](const auto &) {
    // the queue does not delete a fired one-shot timer, and this handler must not remove itself while running
    m_staleTimer = m_timer;
    m_timer = nullptr;
    if (isReceiving()) {
      m_receiver->abort("timed out");
      finishReceive();
    }
  });
}

void FileTransferEndpoint::stopTimeout()
{
  deleteTimer(m_timer);
  deleteTimer(m_staleTimer);
}

} // namespace deskflow::filetransfer
