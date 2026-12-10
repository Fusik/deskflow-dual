/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualClientSettings.h"

#include "common/Constants.h"
#include "common/Settings.h"

#include <QFile>
#include <QHostAddress>
#include <QSettings>

namespace deskflow::gui {

QString dualClientSettingsFile()
{
  return QStringLiteral("%1/%2-dual-client.conf").arg(Settings::settingsPath(), kAppId);
}

bool writeDualClientSettings(const QString &source, const QString &target, const QString &remoteHost)
{
  if (!QFile::exists(source)) {
    qWarning().noquote() << "dual client: settings source missing:" << source;
    return false;
  }
  QFile::remove(target);
  if (!QFile::copy(source, target)) {
    qWarning().noquote() << "dual client: unable to copy settings to:" << target;
    return false;
  }
  QFile::setPermissions(target, QFile::ReadOwner | QFile::WriteOwner);

  QSettings settings(target, QSettings::IniFormat);
  settings.setValue(Settings::Client::RemoteHost, remoteHost);
  settings.setValue(Settings::Log::ToFile, false);
  settings.sync();
  return settings.status() == QSettings::NoError;
}

QString dualClientHosts(const QString &remoteHost, int serverPort)
{
  return QStringLiteral("%1,127.0.0.1:%2").arg(remoteHost.trimmed()).arg(serverPort + 2);
}

std::optional<QString> dualHostFromClients(
    bool enabled, const QString &currentHost, const QStringList &clients, const QHash<QString, QString> &addresses
)
{
  if (!enabled || clients.isEmpty() || !currentHost.isEmpty())
    return std::nullopt;

  const auto &name = clients.last();
  const auto address = addresses.value(name);
  const QHostAddress host(address);
  // a client that came through the reverse tunnel shows up as 127.0.0.1
  if (address.isEmpty() || host.isLoopback())
    return name;

  // a dual-stack listener reports IPv4 peers as ::ffff:a.b.c.d
  bool isIpv4 = false;
  const auto ipv4 = host.toIPv4Address(&isIpv4);
  return isIpv4 ? QHostAddress(ipv4).toString() : address;
}

} // namespace deskflow::gui
