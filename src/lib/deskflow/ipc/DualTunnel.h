/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <string>
#include <vector>

class QHostAddress;
class QTcpServer;
class QTcpSocket;

namespace deskflow::core::ipc {

/**
 * Two-way mode through a reverse tunnel.
 *
 * A computer that cannot accept connections (no admin rights for its firewall, a VPN client
 * blocking inbound traffic) still has to serve its keyboard and mouse to the other computer.
 * Its agent connects out to the other computer's relay and waits; when the other computer's
 * two-way client connects to the relay's local port, the relay hands it one waiting agent
 * connection and the agent connects it to its own server on 127.0.0.1. Bytes are piped as they
 * are, so TLS and the Deskflow protocol run end to end, unchanged.
 */

//! port the relay accepts agents on, next to the server port
quint16 dualTunnelAgentPort(quint16 serverPort);
//! loopback port the local two-way client connects to
quint16 dualTunnelLocalPort(quint16 serverPort);

//! Addresses the relay accepts agents from: the computers connected to this server as clients.
//! The other computer's two-way client connects directly, so its address is known; anyone else on
//! the network is refused. Thread safe (the server updates it, the relay reads it).
void setDualTunnelAllowedPeers(const std::vector<std::string> &addresses);
bool isDualTunnelPeerAllowed(const QHostAddress &address);

//! Copies bytes both ways until one side closes; both sockets are deleted afterwards
void pipeSockets(QTcpSocket *first, QTcpSocket *second);

//! Runs on every two-way server: accepts agents of the other computer and exposes them on loopback
class DualTunnelRelay : public QObject
{
  Q_OBJECT
public:
  explicit DualTunnelRelay(QObject *parent = nullptr);

  //! 0 picks a free port (tests)
  bool listen(quint16 agentPort, quint16 localPort);
  quint16 agentPort() const;
  quint16 localPort() const;
  int idleAgents() const;

Q_SIGNALS:
  void agentReady();

private:
  void onAgentConnection();
  void onLocalConnection();

  QTcpServer *m_agentServer = nullptr;
  QTcpServer *m_localServer = nullptr;
  QList<QPointer<QTcpSocket>> m_idleAgents;
};

//! Runs on every two-way server: keeps one waiting connection to the other computer's relay
class DualTunnelAgent : public QObject
{
  Q_OBJECT
public:
  using HostProvider = std::function<QString()>;

  DualTunnelAgent(HostProvider peerHost, quint16 relayPort, quint16 serverPort, QObject *parent = nullptr);
  void start(int retryMs = 3000);

Q_SIGNALS:
  void waiting();

private:
  void connectToRelay();
  void retryLater();
  void onRelayData();
  void startSession(QTcpSocket *remote);

  HostProvider m_peerHost;
  quint16 m_relayPort;
  quint16 m_serverPort;
  QPointer<QTcpSocket> m_idle;
  QTimer m_retryTimer;
};

} // namespace deskflow::core::ipc
