/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QNetworkAddressEntry>
#include <QObject>

class QTcpSocket;

namespace deskflow::gui {

/**
 * @brief Finds computers in the local network that accept connections on the Deskflow port.
 *
 * Every address of the local IPv4 subnets is probed with a short TCP connect, many at once,
 * so a /24 network takes about a second. Names come from a reverse lookup and may be empty.
 */
class NetworkScanner : public QObject
{
  Q_OBJECT

public:
  explicit NetworkScanner(QObject *parent = nullptr);

  //! IPv4 address entries of the physical network adapters that are up (no loopback, VPN or VM adapters)
  static QList<QNetworkAddressEntry> localSubnets();

  //! Addresses to probe: every host of each subnet except the network, broadcast and own address.
  //! A subnet larger than /24 is cut to the /24 around the own address, so a scan stays short.
  static QList<QHostAddress> hostsToScan(const QList<QNetworkAddressEntry> &subnets);

  void scan(const QList<QHostAddress> &hosts, quint16 port, int timeoutMs = 800);
  bool isScanning() const
  {
    return m_scanning;
  }

Q_SIGNALS:
  //! a computer accepts connections; emitted again with its name once the name is known
  void hostFound(const QString &address, const QString &name);
  void finished();

private:
  void startProbes();
  void probeDone(QTcpSocket *socket, bool open);
  void lookUpName(const QHostAddress &address);
  void checkFinished();
  void finish(int scanId);

  QList<QHostAddress> m_queue;
  quint16 m_port = 0;
  int m_timeoutMs = 0;
  int m_running = 0;
  int m_pendingLookups = 0;
  int m_scanId = 0;
  bool m_scanning = false;
  bool m_deadlineStarted = false;
};

} // namespace deskflow::gui
