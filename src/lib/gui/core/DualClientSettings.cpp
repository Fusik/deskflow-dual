/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualClientSettings.h"

#include "common/Constants.h"
#include "common/Settings.h"

#include <QFile>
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

std::optional<QString> dualHostFromClients(bool enabled, const QString &currentHost, const QStringList &clients)
{
  if (clients.isEmpty())
    return std::nullopt;
  if (!enabled && !currentHost.isEmpty())
    return std::nullopt;
  const auto &candidate = clients.last();
  if (enabled && currentHost == candidate)
    return std::nullopt;
  return candidate;
}

} // namespace deskflow::gui
