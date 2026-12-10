/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class DualTunnelTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void portsFollowServerPort();
  void clientReachesServerThroughTunnel();
  void localConnectionClosedWithoutAgent();
  void agentRetriesUntilRelayListens();
  void strangerOnAgentPortIsDropped();

private:
  Log m_log;
};
