/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class MSWindowsInjectMarkerTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void markerIsDflw();
  void markedEventIsDeskflow();
  void unmarkedEventIsNotDeskflow();
  void bracketKeyIsNeverSkipped();
  void markedNormalKeyIsSkipped();
};
