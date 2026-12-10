/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class FileManifestTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void roundTrip();
  void tooLargeRoundTrip();
  void rejectsBadHeader();
  void rejectsBadId();
  void rejectsTotalMismatch();
  void rejectsUnsafePath();
  void safePathRules();

private:
  Log m_log;
};
