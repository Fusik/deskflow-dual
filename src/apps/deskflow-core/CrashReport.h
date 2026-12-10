/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

//! On a crash, writes the exception and a symbolized call stack to %TEMP%\deskflow-core-crash.txt
//! (and stderr), so a crash on another computer can be diagnosed from a text file. Windows only.
void installCrashReport();
