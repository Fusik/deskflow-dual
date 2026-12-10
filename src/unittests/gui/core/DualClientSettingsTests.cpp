/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualClientSettingsTests.h"

#include "common/Settings.h"
#include "gui/core/DualClientSettings.h"

#include <QSettings>
#include <QTemporaryDir>

void DualClientSettingsTests::copiesAndOverrides()
{
  QTemporaryDir dir;
  const auto source = dir.filePath("main.conf");
  const auto target = dir.filePath("dual.conf");
  {
    QSettings s(source, QSettings::IniFormat);
    s.setValue(Settings::Core::ComputerName, "pc-a");
    s.setValue(Settings::Core::CoreMode, "server");
    s.setValue(Settings::Log::ToFile, true);
    s.setValue(Settings::Client::RemoteHost, "old-host");
  }

  QVERIFY(deskflow::gui::writeDualClientSettings(source, target, "pc-b"));

  QSettings t(target, QSettings::IniFormat);
  QCOMPARE(t.value(Settings::Core::ComputerName).toString(), QStringLiteral("pc-a"));
  QCOMPARE(t.value(Settings::Client::RemoteHost).toString(), QStringLiteral("pc-b"));
  QCOMPARE(t.value(Settings::Log::ToFile).toBool(), false);
}

void DualClientSettingsTests::failsOnMissingSource()
{
  QTemporaryDir dir;
  QVERIFY(!deskflow::gui::writeDualClientSettings(dir.filePath("nope.conf"), dir.filePath("dual.conf"), "pc-b"));
}

QTEST_MAIN(DualClientSettingsTests)
