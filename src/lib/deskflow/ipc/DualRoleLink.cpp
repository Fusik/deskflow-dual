/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualRoleLink.h"

#include "base/Log.h"

#include <QLocalServer>
#include <QLocalSocket>

namespace deskflow::core::ipc {

namespace {
const QByteArray kEnterMessage = QByteArrayLiteral("ENTER\n");
}

QString dualRoleLinkName()
{
  return QStringLiteral("deskflow-dual-%1").arg(qEnvironmentVariable("USERNAME", QStringLiteral("user")));
}

DualRoleLinkServer::DualRoleLinkServer(const QString &name, QObject *parent)
    : QObject(parent),
      m_name(name),
      m_server(new QLocalServer(this))
{
  connect(m_server, &QLocalServer::newConnection, this, &DualRoleLinkServer::onNewConnection);
}

bool DualRoleLinkServer::listen()
{
  QLocalServer::removeServer(m_name);
  if (!m_server->listen(m_name)) {
    LOG_WARN("dual role link failed to listen on: %s", qPrintable(m_name));
    return false;
  }
  LOG_DEBUG("dual role link listening on: %s", qPrintable(m_name));
  return true;
}

void DualRoleLinkServer::onNewConnection()
{
  while (auto *socket = m_server->nextPendingConnection()) {
    connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
      while (socket->canReadLine()) {
        if (socket->readLine() == kEnterMessage) {
          LOG_DEBUG("dual role link: local client entered");
          Q_EMIT enterReceived();
        }
      }
    });
  }
}

DualRoleLinkClient::DualRoleLinkClient(const QString &name, QObject *parent, int retryMs)
    : QObject(parent),
      m_name(name),
      m_socket(new QLocalSocket(this))
{
  m_retryTimer.setInterval(retryMs);
  connect(&m_retryTimer, &QTimer::timeout, this, &DualRoleLinkClient::tryConnect);
  connect(m_socket, &QLocalSocket::connected, &m_retryTimer, &QTimer::stop);
  connect(m_socket, &QLocalSocket::disconnected, &m_retryTimer, qOverload<>(&QTimer::start));
  connect(m_socket, &QLocalSocket::errorOccurred, this, [this] {
    if (!m_retryTimer.isActive())
      m_retryTimer.start();
  });
}

void DualRoleLinkClient::start()
{
  tryConnect();
}

bool DualRoleLinkClient::isConnected() const
{
  return m_socket->state() == QLocalSocket::ConnectedState;
}

void DualRoleLinkClient::sendEnter()
{
  if (!isConnected()) {
    LOG_WARN("dual role link not connected, local server not told about enter");
    return;
  }
  m_socket->write(kEnterMessage);
  m_socket->flush();
}

void DualRoleLinkClient::tryConnect()
{
  if (m_socket->state() != QLocalSocket::UnconnectedState)
    return;
  m_socket->connectToServer(m_name);
}

} // namespace deskflow::core::ipc
