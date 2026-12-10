/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class FileReceiverTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void receivesFilesAndFolders();
  void rejectsFileOutsideManifest();
  void rejectsTooManyBytes();
  void rejectsDataWithoutStart();
  void errorChunkFails();
  void abortDeletesFolder();
  void endBeforeAllFilesFails();
  void cleanupRemovesOldFolders();

private:
  Log m_log;
};
