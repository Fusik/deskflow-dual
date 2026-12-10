/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualRoleLinkTests.h"

#include "deskflow/ipc/DualRoleLink.h"

#include <QSignalSpy>

using namespace deskflow::core::ipc;

void DualRoleLinkTests::nameContainsUser()
{
  QVERIFY(dualRoleLinkName().startsWith(QStringLiteral("deskflow-dual-")));
}

void DualRoleLinkTests::enterReachesServer()
{
  const auto name = QStringLiteral("dual-test-enter");
  DualRoleLinkServer server(name);
  QVERIFY(server.listen());
  QSignalSpy spy(&server, &DualRoleLinkServer::enterReceived);

  DualRoleLinkClient client(name, nullptr, 50);
  client.start();
  QTRY_VERIFY(client.isConnected());

  client.sendEnter();
  QTRY_COMPARE(spy.count(), 1);
}

void DualRoleLinkTests::clientConnectsWhenServerStartsLater()
{
  const auto name = QStringLiteral("dual-test-late");
  DualRoleLinkClient client(name, nullptr, 50);
  client.start();
  QTest::qWait(150);
  QVERIFY(!client.isConnected());

  DualRoleLinkServer server(name);
  QVERIFY(server.listen());
  QTRY_VERIFY(client.isConnected());
}

QTEST_MAIN(DualRoleLinkTests)
