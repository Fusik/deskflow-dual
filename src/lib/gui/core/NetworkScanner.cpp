/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "NetworkScanner.h"

#include "NetworkMonitor.h"

#include <QHostInfo>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QSet>
#include <QTcpSocket>
#include <QTimer>

namespace deskflow::gui {

namespace {
// probes running at once; a /24 network is two rounds
constexpr int kParallelProbes = 128;
// how long names may take after the last probe; a failed reverse lookup can take seconds
constexpr int kNameLookupMs = 2500;
// a bigger subnet is cut to the /24 around the own address
constexpr int kSmallestPrefix = 24;
// /31 and /32 have no other hosts to look for
constexpr int kLargestPrefix = 30;

bool isVmOrVpn(const QNetworkInterface &interface)
{
  static const auto extraVirtual = QRegularExpression(
      QStringLiteral("VirtualBox|VMware|Hyper-V|Loopback|TAP-|WireGuard|Tailscale|ZeroTier"),
      QRegularExpression::CaseInsensitiveOption
  );
  const auto name = interface.humanReadableName();
  return NetworkMonitor::isVirtualInterface(name) || extraVirtual.match(name).hasMatch() ||
         extraVirtual.match(interface.name()).hasMatch() || interface.type() == QNetworkInterface::Virtual ||
         (interface.flags() & QNetworkInterface::IsPointToPoint);
}
} // namespace

NetworkScanner::NetworkScanner(QObject *parent) : QObject(parent)
{
  // nothing else to set up
}

QList<QNetworkAddressEntry> NetworkScanner::localSubnets()
{
  QList<QNetworkAddressEntry> result;
  const auto interfaces = QNetworkInterface::allInterfaces();
  for (const auto &interface : interfaces) {
    const auto flags = interface.flags();
    if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) ||
        (flags & QNetworkInterface::IsLoopBack) || isVmOrVpn(interface))
      continue;
    for (const auto &entry : interface.addressEntries()) {
      if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.ip().isLoopback() &&
          !entry.ip().isLinkLocal())
        result.append(entry);
    }
  }
  return result;
}

QList<QHostAddress> NetworkScanner::hostsToScan(const QList<QNetworkAddressEntry> &subnets)
{
  QSet<quint32> own;
  for (const auto &entry : subnets)
    own.insert(entry.ip().toIPv4Address());

  QList<QHostAddress> result;
  QSet<quint32> seen;
  for (const auto &entry : subnets) {
    if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
      continue;
    const int prefix = std::max(entry.prefixLength(), kSmallestPrefix);
    if (prefix > kLargestPrefix)
      continue;

    const quint32 ip = entry.ip().toIPv4Address();
    const quint32 mask = 0xFFFFFFFFu << (32 - prefix);
    const quint32 network = ip & mask;
    const quint32 broadcast = network | ~mask;
    for (quint32 host = network + 1; host < broadcast; ++host) {
      if (own.contains(host) || seen.contains(host))
        continue;
      seen.insert(host);
      result.append(QHostAddress(host));
    }
  }
  return result;
}

void NetworkScanner::scan(const QList<QHostAddress> &hosts, quint16 port, int timeoutMs)
{
  if (m_scanning)
    return;

  ++m_scanId;
  m_queue = hosts;
  m_port = port;
  m_timeoutMs = timeoutMs;
  m_running = 0;
  m_pendingLookups = 0;
  m_deadlineStarted = false;
  m_scanning = true;

  startProbes();
  checkFinished();
}

void NetworkScanner::startProbes()
{
  while (m_running < kParallelProbes && !m_queue.isEmpty()) {
    const auto address = m_queue.takeFirst();
    auto *socket = new QTcpSocket(this);
    socket->setProperty("probeAddress", address.toString());
    ++m_running;

    connect(socket, &QTcpSocket::connected, this, [this, socket] { probeDone(socket, true); });
    connect(socket, &QTcpSocket::errorOccurred, this, [this, socket] { probeDone(socket, false); });
    QTimer::singleShot(m_timeoutMs, socket, [this, socket] { probeDone(socket, false); });

    socket->connectToHost(address, m_port);
  }
}

void NetworkScanner::probeDone(QTcpSocket *socket, bool open)
{
  // the timeout may still fire after connected or an error
  if (socket->property("probeDone").toBool())
    return;
  socket->setProperty("probeDone", true);

  const QHostAddress address(socket->property("probeAddress").toString());
  socket->disconnect(this);
  socket->abort();
  socket->deleteLater();
  --m_running;

  if (open) {
    Q_EMIT hostFound(address.toString(), QString());
    lookUpName(address);
  }

  startProbes();
  checkFinished();
}

void NetworkScanner::lookUpName(const QHostAddress &address)
{
  ++m_pendingLookups;
  const int scanId = m_scanId;
  QHostInfo::lookupHost(address.toString(), this, [this, address, scanId](const QHostInfo &info) {
    if (scanId != m_scanId || !m_scanning)
      return;
    --m_pendingLookups;
    const auto name = info.hostName();
    if (info.error() == QHostInfo::NoError && !name.isEmpty() && name != address.toString())
      Q_EMIT hostFound(address.toString(), name);
    checkFinished();
  });
}

void NetworkScanner::checkFinished()
{
  if (!m_scanning || m_running > 0 || !m_queue.isEmpty())
    return;

  if (m_pendingLookups == 0) {
    finish(m_scanId);
    return;
  }

  if (!m_deadlineStarted) {
    m_deadlineStarted = true;
    const int scanId = m_scanId;
    QTimer::singleShot(kNameLookupMs, this, [this, scanId] { finish(scanId); });
  }
}

void NetworkScanner::finish(int scanId)
{
  if (scanId != m_scanId || !m_scanning)
    return;
  m_scanning = false;
  Q_EMIT finished();
}

} // namespace deskflow::gui
