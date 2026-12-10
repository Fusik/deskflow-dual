/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class FileTransferEndpointTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void transfersBetweenEndpoints();
  void tooLargeOnlyNotifies();
  void oversizedManifestIsRefused();
  void unknownOfferFails();
  void newManifestReplacesOld();
  void sameManifestDownloadsOnce();
  void duplicateWhileReceivingCompletesBoth();

private:
  Log m_log;
};
