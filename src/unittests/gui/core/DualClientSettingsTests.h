/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class DualClientSettingsTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void copiesAndOverrides();
  void failsOnMissingSource();
  void autoHostNoClients();
  void autoHostFillsEmptyHost();
  void autoHostOnlyInTwoWayMode();
  void autoHostKeepsUserHost();
  void autoHostPrefersAddress();
  void autoHostIgnoresTunnelAddress();
  void clientHostsAddTunnel();
};
