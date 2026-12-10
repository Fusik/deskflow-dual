/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualTunnel.h"

#include "base/Log.h"

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>

#include <mutex>
#include <set>

namespace deskflow::core::ipc {

namespace {
// first bytes of an agent connection; anything else is closed
const QByteArray kAgentHello = QByteArrayLiteral("DFTUNNEL1\n");
// sent by the relay when a local client takes the agent connection
constexpr char kGo = 'G';
// waiting agent connections kept by the relay; the agent keeps one, extra ones are stale
constexpr int kMaxIdleAgents = 4;
constexpr int kHelloTimeoutMs = 5000;
// most bytes a pipe holds per direction: the loopback side drains at once, the network side may be
// a slow VPN, so without a limit a whole file would wait in memory
constexpr qint64 kPipeBufferBytes = 1024 * 1024;
// a waiting connection is replaced after this long: a dead one (VPN reconnect, sleep) is not noticed
// by TCP for hours
constexpr int kIdleRefreshMs = 60000;

std::mutex s_allowedMutex;
std::set<quint32> s_allowedPeers;

//! IPv4 value of an address, also when written as ::ffff:a.b.c.d; 0 when it is not IPv4
quint32 ipv4Of(const QHostAddress &address)
{
  bool ok = false;
  const auto value = address.toIPv4Address(&ok);
  return ok ? value : 0;
}

void keepAlive(QTcpSocket *socket)
{
  socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
  socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
}
} // namespace

quint16 dualTunnelAgentPort(quint16 serverPort)
{
  return static_cast<quint16>(serverPort + 1);
}

quint16 dualTunnelLocalPort(quint16 serverPort)
{
  return static_cast<quint16>(serverPort + 2);
}

void setDualTunnelAllowedPeers(const std::vector<std::string> &addresses)
{
  std::set<quint32> allowed;
  for (const auto &address : addresses) {
    if (const auto ip = ipv4Of(QHostAddress(QString::fromStdString(address))))
      allowed.insert(ip);
  }
  std::scoped_lock lock{s_allowedMutex};
  s_allowedPeers = std::move(allowed);
}

bool isDualTunnelPeerAllowed(const QHostAddress &address)
{
  const auto ip = ipv4Of(address);
  std::scoped_lock lock{s_allowedMutex};
  return ip != 0 && s_allowedPeers.contains(ip);
}

void pipeSockets(QTcpSocket *first, QTcpSocket *second)
{
  keepAlive(first);
  keepAlive(second);
  // Qt stops reading from the system when its buffer is full, so TCP slows the sender down
  first->setReadBufferSize(kPipeBufferBytes);
  second->setReadBufferSize(kPipeBufferBytes);

  // copy only what the other side can still queue; the rest waits for bytesWritten
  auto forward = [](QTcpSocket *from, QTcpSocket *to) {
    const auto room = kPipeBufferBytes - to->bytesToWrite();
    if (room > 0 && from->bytesAvailable() > 0)
      to->write(from->read(room));
  };
  auto drain = [](QTcpSocket *from, QTcpSocket *to) {
    if (from->bytesAvailable() > 0)
      to->write(from->readAll());
  };
  auto close = [drain, first, second] {
    // let pending bytes out before closing the other side
    drain(first, second);
    drain(second, first);
    first->disconnect();
    second->disconnect();
    first->disconnectFromHost();
    second->disconnectFromHost();
    first->deleteLater();
    second->deleteLater();
  };

  QObject::connect(first, &QTcpSocket::readyRead, second, [forward, first, second] { forward(first, second); });
  QObject::connect(second, &QTcpSocket::readyRead, first, [forward, first, second] { forward(second, first); });
  QObject::connect(second, &QTcpSocket::bytesWritten, first, [forward, first, second] { forward(first, second); });
  QObject::connect(first, &QTcpSocket::bytesWritten, second, [forward, first, second] { forward(second, first); });
  QObject::connect(first, &QTcpSocket::disconnected, second, close);
  QObject::connect(second, &QTcpSocket::disconnected, first, close);

  // bytes that came before the pipe existed (e.g. the TLS client hello)
  forward(first, second);
  forward(second, first);
}

// ---------------------------------------------------------------- relay

DualTunnelRelay::DualTunnelRelay(QObject *parent)
    : QObject(parent),
      m_agentServer(new QTcpServer(this)),
      m_localServer(new QTcpServer(this))
{
  connect(m_agentServer, &QTcpServer::newConnection, this, &DualTunnelRelay::onAgentConnection);
  connect(m_localServer, &QTcpServer::newConnection, this, &DualTunnelRelay::onLocalConnection);
}

bool DualTunnelRelay::listen(quint16 agentPort, quint16 localPort)
{
  if (!m_agentServer->listen(QHostAddress::Any, agentPort)) {
    LOG_WARN("two-way tunnel: cannot listen on port %d: %s", agentPort, qPrintable(m_agentServer->errorString()));
    return false;
  }
  if (!m_localServer->listen(QHostAddress::LocalHost, localPort)) {
    LOG_WARN("two-way tunnel: cannot listen on port %d: %s", localPort, qPrintable(m_localServer->errorString()));
    m_agentServer->close();
    return false;
  }
  LOG_DEBUG("two-way tunnel: relay on ports %d and %d", m_agentServer->serverPort(), m_localServer->serverPort());
  return true;
}

quint16 DualTunnelRelay::agentPort() const
{
  return m_agentServer->serverPort();
}

quint16 DualTunnelRelay::localPort() const
{
  return m_localServer->serverPort();
}

int DualTunnelRelay::idleAgents() const
{
  int count = 0;
  for (const auto &agent : m_idleAgents) {
    if (agent && agent->state() == QAbstractSocket::ConnectedState)
      ++count;
  }
  return count;
}

void DualTunnelRelay::onAgentConnection()
{
  while (auto *socket = m_agentServer->nextPendingConnection()) {
    if (!isDualTunnelPeerAllowed(socket->peerAddress())) {
      // not a computer connected to this server: it could offer its own server to our two-way client
      LOG_DEBUG("two-way tunnel: refused %s, not a connected computer", qPrintable(socket->peerAddress().toString()));
      socket->abort();
      socket->deleteLater();
      continue;
    }
    socket->setParent(this);
    keepAlive(socket);

    // a connection that does not introduce itself as an agent in time is closed
    QTimer::singleShot(kHelloTimeoutMs, socket, [socket] {
      if (!socket->property("tunnelAgent").toBool())
        socket->abort();
    });
    connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
      if (socket->property("tunnelAgent").toBool() || socket->bytesAvailable() < kAgentHello.size())
        return;
      if (socket->read(kAgentHello.size()) != kAgentHello) {
        socket->abort();
        return;
      }
      socket->setProperty("tunnelAgent", true);
      m_idleAgents.append(socket);
      while (m_idleAgents.size() > kMaxIdleAgents) {
        if (auto stale = m_idleAgents.takeFirst())
          stale->abort();
      }
      LOG_DEBUG("two-way tunnel: computer %s is waiting", qPrintable(socket->peerAddress().toString()));
      Q_EMIT agentReady();
    });
    connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
  }
}

void DualTunnelRelay::onLocalConnection()
{
  while (auto *local = m_localServer->nextPendingConnection()) {
    QTcpSocket *agent = nullptr;
    while (!m_idleAgents.isEmpty() && !agent) {
      auto candidate = m_idleAgents.takeFirst();
      if (candidate && candidate->state() == QAbstractSocket::ConnectedState)
        agent = candidate;
    }

    if (!agent) {
      // nobody waiting: the client tries its next address
      LOG_DEBUG("two-way tunnel: no computer waiting, local connection closed");
      local->abort();
      local->deleteLater();
      continue;
    }

    LOG_INFO("two-way tunnel: connecting through %s", qPrintable(agent->peerAddress().toString()));
    agent->disconnect(this);
    agent->setParent(nullptr);
    local->setParent(nullptr);
    agent->write(&kGo, 1);
    pipeSockets(local, agent);
  }
}

// ---------------------------------------------------------------- agent

DualTunnelAgent::DualTunnelAgent(HostProvider peerHost, quint16 relayPort, quint16 serverPort, QObject *parent)
    : QObject(parent),
      m_peerHost(std::move(peerHost)),
      m_relayPort(relayPort),
      m_serverPort(serverPort)
{
  m_retryTimer.setSingleShot(true);
  connect(&m_retryTimer, &QTimer::timeout, this, &DualTunnelAgent::connectToRelay);
}

void DualTunnelAgent::start(int retryMs)
{
  m_retryTimer.setInterval(retryMs);
  connectToRelay();
}

void DualTunnelAgent::retryLater()
{
  if (!m_retryTimer.isActive())
    m_retryTimer.start();
}

void DualTunnelAgent::connectToRelay()
{
  if (m_idle)
    return;

  const auto host = m_peerHost();
  if (host.isEmpty()) {
    retryLater();
    return;
  }

  auto *socket = new QTcpSocket(this);
  m_idle = socket;
  connect(socket, &QTcpSocket::connected, this, [this, socket] {
    keepAlive(socket);
    socket->write(kAgentHello);
    LOG_DEBUG("two-way tunnel: waiting at %s", qPrintable(socket->peerName()));
    QTimer::singleShot(kIdleRefreshMs, socket, [this, socket] {
      if (m_idle != socket)
        return;
      // still unused: open a fresh one
      m_idle = nullptr;
      socket->disconnect(this);
      socket->abort();
      socket->deleteLater();
      connectToRelay();
    });
    Q_EMIT waiting();
  });
  connect(socket, &QTcpSocket::readyRead, this, &DualTunnelAgent::onRelayData);
  connect(socket, &QTcpSocket::errorOccurred, this, [this, socket] {
    // the other computer has no relay or cannot be reached: quietly try again
    socket->deleteLater();
    retryLater();
  });
  connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
    socket->deleteLater();
    retryLater();
  });
  socket->connectToHost(host, m_relayPort);
}

void DualTunnelAgent::onRelayData()
{
  auto *remote = qobject_cast<QTcpSocket *>(sender());
  if (!remote || remote != m_idle)
    return;

  char go = 0;
  if (remote->read(&go, 1) != 1)
    return;
  if (go != kGo) {
    remote->abort();
    return;
  }

  // this connection now carries a session; keep the next one waiting
  m_idle = nullptr;
  startSession(remote);
  connectToRelay();
}

void DualTunnelAgent::startSession(QTcpSocket *remote)
{
  remote->disconnect(this);
  remote->setParent(nullptr);

  auto *local = new QTcpSocket();
  connect(local, &QTcpSocket::connected, this, [remote, local] {
    LOG_INFO("two-way tunnel: other computer connected through the tunnel");
    local->disconnect();
    pipeSockets(remote, local);
  });
  connect(local, &QTcpSocket::errorOccurred, this, [remote, local] {
    LOG_WARN("two-way tunnel: local server not reachable: %s", qPrintable(local->errorString()));
    local->disconnect();
    remote->abort();
    remote->deleteLater();
    local->deleteLater();
  });
  local->connectToHost(QHostAddress::LocalHost, m_serverPort);
}

} // namespace deskflow::core::ipc
