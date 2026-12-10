/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QString>

namespace deskflow::gui {

//! Path of the settings file used by the second (client role) core process
QString dualClientSettingsFile();

//! Copies the main settings to target and switches them to client role pointing at remoteHost.
//! File logging is turned off so the two core processes do not write the same log file.
bool writeDualClientSettings(const QString &source, const QString &target, const QString &remoteHost);

} // namespace deskflow::gui
