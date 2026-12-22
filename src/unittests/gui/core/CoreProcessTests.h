/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTemporaryDir>
#include <QTest>

class CoreProcessTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void initTestCase();
  void cleanupTestCase();
  // the core ignores QProcess::terminate() on Windows and its IPC is not connected right after start
  void stopRightAfterStart();
  void startWhileStopping();
  void stopCancelsPendingStart();
  void restartLeavesOneProcess();
  void replacesOrphanedCore();
  void givesUpWhenExistingCoreStays();

private:
  QTemporaryDir m_settingsDir;
};
