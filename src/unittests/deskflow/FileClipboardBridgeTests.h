/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class FileClipboardBridgeTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void toWireReplacesPathsWithManifest();
  void toWireKeepsText();
  void toWireSkipsIncoming();
  void fromWireSplitsManifest();
  void fromWireWithoutFiles();
  void setLocalFilesJoinsPaths();
  void sameFilesAreRecognised();

private:
  Log m_log;
};
