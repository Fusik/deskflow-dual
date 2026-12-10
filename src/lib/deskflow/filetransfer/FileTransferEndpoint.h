/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/filetransfer/FileManifest.h"
#include "deskflow/filetransfer/FileOfferRegistry.h"
#include "deskflow/filetransfer/FileReceiver.h"
#include "deskflow/filetransfer/FileSender.h"

#include <QString>

#include <functional>
#include <memory>

class IEventQueue;
class EventQueueTimer;
namespace deskflow {
class IStream;
}

namespace deskflow::filetransfer {

//! File copy over one Deskflow connection: serves our offers and downloads the peer's
class FileTransferEndpoint
{
public:
  using RequestFn = std::function<void(const std::string &id)>;
  using ChunkFn = std::function<void(ChunkType, const std::string &)>;
  using CompletedFn = std::function<void(const std::vector<std::string> &paths)>;
  using NotifyFn = std::function<void(const QString &)>;

  //! events and stream may be null (tests): then there is no timeout and onFlushed must be called by hand
  FileTransferEndpoint(
      IEventQueue *events, deskflow::IStream *stream, FileOfferRegistry &registry, RequestFn sendRequest,
      ChunkFn sendChunk, NotifyFn notify = {}
  );
  ~FileTransferEndpoint();

  void startReceive(const FileManifest &manifest, CompletedFn onCompleted);
  void onRequest(const std::string &id);
  void onChunk(ChunkType type, std::string_view payload);
  void onFlushed();

  bool isReceiving() const;
  void setIncomingFolder(std::filesystem::path folder)
  {
    m_incoming = std::move(folder);
  }

private:
  void notify(const QString &state, const FileManifest &manifest, const QString &text = {});
  void finishReceive();
  void restartTimeout();
  void stopTimeout();
  void schedulePacedSend();
  void deleteTimer(EventQueueTimer *&timer);

  IEventQueue *m_events;
  deskflow::IStream *m_stream;
  FileOfferRegistry &m_registry;
  RequestFn m_sendRequest;
  ChunkFn m_sendChunk;
  NotifyFn m_notify;
  std::filesystem::path m_incoming = incomingRoot();
  std::unique_ptr<FileSender> m_sender;
  std::unique_ptr<FileReceiver> m_receiver;
  std::vector<CompletedFn> m_onCompleted; //!< one per clipboard waiting for this download
  std::string m_lastCompletedId;                 //!< same offer again: reuse instead of downloading
  std::vector<std::string> m_lastCompletedPaths;
  EventQueueTimer *m_timer = nullptr;
  EventQueueTimer *m_staleTimer = nullptr; //!< fired one-shot timer, deleted outside its own handler
  //! next chunk is sent from a 0 s timer: timers run only when the event queue is empty,
  //! so keep-alive timers are not starved by a stream of flush events
  EventQueueTimer *m_paceTimer = nullptr;
  EventQueueTimer *m_stalePaceTimer = nullptr;
};

} // namespace deskflow::filetransfer
