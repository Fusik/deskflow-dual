/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class FileOfferRegistryTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void walksFoldersRecursively();
  void reusesIdForSameSelection();
  void newIdWhenFilesChange();
  void tooLargeBySize();
  void tooLargeByCount();
  void skipsMissingPaths();
  void keepsOnlyLatestOffers();

private:
  Log m_log;
};
