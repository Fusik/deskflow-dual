/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include <optional>

namespace deskflow::gui {

//! Path of the settings file used by the second (client role) core process
QString dualClientSettingsFile();

//! Copies the main settings to target and switches them to client role pointing at remoteHost.
//! File logging is turned off so the two core processes do not write the same log file.
bool writeDualClientSettings(const QString &source, const QString &target, const QString &remoteHost);

//! In two-way mode an empty "connect to" field is filled with the computer that connected to this one:
//! its IP address when known (a name may not resolve on a public network), else its name.
//! A host that is already set is the user's choice and is never replaced.
//! Address list for the two-way client: the other computer directly, then the reverse tunnel on loopback
//! (port + 2), which works when the other computer cannot accept connections (no admin rights, VPN)
QString dualClientHosts(const QString &remoteHost, int serverPort);

std::optional<QString> dualHostFromClients(
    bool enabled, const QString &currentHost, const QStringList &clients, const QHash<QString, QString> &addresses = {}
);

} // namespace deskflow::gui
