/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "CoreArgParserTests.h"

#include "CoreArgParser.h"
#include "common/Constants.h"

void CoreArgParserTests::ipcNameDefault()
{
  CoreArgParser parser({"deskflow-core", "client"});
  QCOMPARE(parser.ipcName(), QString(kCoreIpcName));
}

void CoreArgParserTests::ipcNameOverride()
{
  CoreArgParser parser({"deskflow-core", "client", "--ipc-name", "deskflow-core-client"});
  QCOMPARE(parser.ipcName(), QStringLiteral("deskflow-core-client"));
}

void CoreArgParserTests::dualModeFlag()
{
  QVERIFY(!CoreArgParser({"deskflow-core", "server"}).dualMode());
  QVERIFY(CoreArgParser({"deskflow-core", "server", "--dual"}).dualMode());
}

QTEST_MAIN(CoreArgParserTests)
