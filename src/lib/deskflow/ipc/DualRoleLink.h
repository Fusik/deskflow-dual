/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QObject>
#include <QTimer>

class QLocalServer;
class QLocalSocket;

namespace deskflow::core::ipc {

//! Local channel name shared by the server and client core of one user
QString dualRoleLinkName();

//! Runs in the server-role core; emits enterReceived when the local client got the cursor
class DualRoleLinkServer : public QObject
{
  Q_OBJECT
public:
  explicit DualRoleLinkServer(const QString &name, QObject *parent = nullptr);
  bool listen();

Q_SIGNALS:
  void enterReceived();

private:
  void onNewConnection();
  QString m_name;
  QLocalServer *m_server = nullptr;
};

//! Runs in the client-role core; tells the local server that the cursor arrived here
class DualRoleLinkClient : public QObject
{
  Q_OBJECT
public:
  explicit DualRoleLinkClient(const QString &name, QObject *parent = nullptr, int retryMs = 2000);
  void start();
  bool isConnected() const;

public Q_SLOTS:
  void sendEnter();

private:
  void tryConnect();
  QString m_name;
  QLocalSocket *m_socket = nullptr;
  QTimer m_retryTimer;
};

} // namespace deskflow::core::ipc
