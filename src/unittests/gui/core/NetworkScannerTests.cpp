/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "NetworkScannerTests.h"

#include "gui/core/NetworkScanner.h"

#include <QSignalSpy>
#include <QTcpServer>

using deskflow::gui::NetworkScanner;

namespace {
QNetworkAddressEntry entry(const QString &ip, int prefix)
{
  QNetworkAddressEntry result;
  result.setIp(QHostAddress(ip));
  result.setPrefixLength(prefix);
  return result;
}
} // namespace

void NetworkScannerTests::hostsOfClassCSubnet()
{
  const auto hosts = NetworkScanner::hostsToScan({entry("192.168.1.77", 24)});

  QCOMPARE(hosts.size(), 253);
  QVERIFY(hosts.contains(QHostAddress("192.168.1.1")));
  QVERIFY(hosts.contains(QHostAddress("192.168.1.254")));
  QVERIFY(!hosts.contains(QHostAddress("192.168.1.0")));
  QVERIFY(!hosts.contains(QHostAddress("192.168.1.255")));
  QVERIFY(!hosts.contains(QHostAddress("192.168.1.77")));
}

void NetworkScannerTests::bigSubnetIsCutToOwnClassC()
{
  const auto hosts = NetworkScanner::hostsToScan({entry("10.0.5.9", 16)});

  QCOMPARE(hosts.size(), 253);
  QVERIFY(hosts.contains(QHostAddress("10.0.5.1")));
  QVERIFY(!hosts.contains(QHostAddress("10.0.4.1")));
}

void NetworkScannerTests::skipsPointToPointAndIpv6()
{
  QVERIFY(NetworkScanner::hostsToScan({entry("10.1.1.1", 32), entry("10.1.1.2", 31)}).isEmpty());
  QVERIFY(NetworkScanner::hostsToScan({entry("fe80::1", 64)}).isEmpty());
}

void NetworkScannerTests::subnetsAreNotRepeated()
{
  const auto hosts = NetworkScanner::hostsToScan({entry("192.168.1.77", 24), entry("192.168.1.78", 24)});

  QCOMPARE(hosts.size(), 252);
}

void NetworkScannerTests::findsListeningHost()
{
  QTcpServer server;
  QVERIFY(server.listen(QHostAddress::LocalHost));

  NetworkScanner scanner;
  QSignalSpy found(&scanner, &NetworkScanner::hostFound);
  QSignalSpy finished(&scanner, &NetworkScanner::finished);

  // the second address is not listening on the port, so it must not be reported
  scanner.scan({QHostAddress("127.0.0.1"), QHostAddress("127.0.0.2")}, server.serverPort(), 1500);

  QVERIFY(finished.wait(10000));
  QVERIFY(!found.isEmpty());
  for (const auto &args : found)
    QCOMPARE(args.at(0).toString(), QStringLiteral("127.0.0.1"));
  QVERIFY(!scanner.isScanning());
}

void NetworkScannerTests::emptyScanFinishes()
{
  NetworkScanner scanner;
  QSignalSpy finished(&scanner, &NetworkScanner::finished);

  scanner.scan({}, 24800);

  QCOMPARE(finished.size(), 1);
  QVERIFY(!scanner.isScanning());
}

QTEST_MAIN(NetworkScannerTests)
