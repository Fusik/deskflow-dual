/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class NetworkScannerTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void hostsOfClassCSubnet();
  void bigSubnetIsCutToOwnClassC();
  void skipsPointToPointAndIpv6();
  void subnetsAreNotRepeated();
  void findsListeningHost();
  void emptyScanFinishes();
};
