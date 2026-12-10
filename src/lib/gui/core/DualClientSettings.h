/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace deskflow::gui {

//! Path of the settings file used by the second (client role) core process
QString dualClientSettingsFile();

//! Copies the main settings to target and switches them to client role pointing at remoteHost.
//! File logging is turned off so the two core processes do not write the same log file.
bool writeDualClientSettings(const QString &source, const QString &target, const QString &remoteHost);

//! Two-way mode follows the connected client: returns the host to switch to, or nothing to keep the settings.
//! A host saved while two-way mode is off means the user turned it off, so it is left alone.
std::optional<QString> dualHostFromClients(bool enabled, const QString &currentHost, const QStringList &clients);

} // namespace deskflow::gui
