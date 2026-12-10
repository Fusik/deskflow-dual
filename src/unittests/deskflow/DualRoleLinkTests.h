/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class DualRoleLinkTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void nameContainsUser();
  void enterReachesServer();
  void clientConnectsWhenServerStartsLater();

private:
  Log m_log;
};
