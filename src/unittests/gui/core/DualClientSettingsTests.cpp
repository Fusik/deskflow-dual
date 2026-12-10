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

using deskflow::gui::dualClientHosts;
using deskflow::gui::dualHostFromClients;

void DualClientSettingsTests::autoHostNoClients()
{
  QVERIFY(!dualHostFromClients(true, QString(), {}).has_value());
}

void DualClientSettingsTests::autoHostFillsEmptyHost()
{
  QCOMPARE(dualHostFromClients(true, QString(), {"PC-B"}).value(), QStringLiteral("PC-B"));
}

void DualClientSettingsTests::autoHostOnlyInTwoWayMode()
{
  QVERIFY(!dualHostFromClients(false, QString(), {"PC-B"}).has_value());
}

void DualClientSettingsTests::autoHostKeepsUserHost()
{
  QVERIFY(!dualHostFromClients(true, "192.168.1.77", {"PC-C"}).has_value());
}

void DualClientSettingsTests::autoHostPrefersAddress()
{
  QCOMPARE(
      dualHostFromClients(true, QString(), {"PC-B"}, {{"PC-B", "192.168.1.50"}}).value(),
      QStringLiteral("192.168.1.50")
  );
  QCOMPARE(
      dualHostFromClients(true, QString(), {"PC-B"}, {{"PC-B", "::ffff:192.168.1.50"}}).value(),
      QStringLiteral("192.168.1.50")
  );
}

void DualClientSettingsTests::autoHostIgnoresTunnelAddress()
{
  QCOMPARE(
      dualHostFromClients(true, QString(), {"PC-B"}, {{"PC-B", "::ffff:127.0.0.1"}}).value(), QStringLiteral("PC-B")
  );
}

void DualClientSettingsTests::clientHostsAddTunnel()
{
  QCOMPARE(dualClientHosts(" 192.168.1.82 ", 24800), QStringLiteral("192.168.1.82,127.0.0.1:24802"));
}

QTEST_MAIN(DualClientSettingsTests)
