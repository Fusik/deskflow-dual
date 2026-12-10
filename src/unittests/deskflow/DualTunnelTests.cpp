/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualTunnelTests.h"

#include "deskflow/ipc/DualTunnel.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QHostAddress>
#include <QTcpSocket>

using namespace deskflow::core::ipc;

namespace {
//! stands in for the Deskflow server: answers "hello" with "world"
class EchoServer : public QTcpServer
{
public:
  QByteArray received;
  EchoServer()
  {
    connect(this, &QTcpServer::newConnection, this, [this] {
      auto *socket = nextPendingConnection();
      connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
        received += socket->readAll();
        if (received == "hello")
          socket->write("world");
      });
    });
  }
};

quint16 freePort()
{
  QTcpServer probe;
  probe.listen(QHostAddress::LocalHost, 0);
  return probe.serverPort();
}
} // namespace

void DualTunnelTests::init()
{
  // the agents in these tests connect from this computer
  setDualTunnelAllowedPeers({"127.0.0.1"});
}

void DualTunnelTests::portsFollowServerPort()
{
  QCOMPARE(dualTunnelAgentPort(24800), quint16(24801));
  QCOMPARE(dualTunnelLocalPort(24800), quint16(24802));
}

void DualTunnelTests::clientReachesServerThroughTunnel()
{
  EchoServer server;
  QVERIFY(server.listen(QHostAddress::LocalHost, 0));
  DualTunnelRelay relay;
  QVERIFY(relay.listen(0, 0));
  QSignalSpy ready(&relay, &DualTunnelRelay::agentReady);

  DualTunnelAgent agent([] { return QStringLiteral("127.0.0.1"); }, relay.agentPort(), server.serverPort());
  agent.start(100);
  QVERIFY(ready.wait(5000));

  QTcpSocket client;
  client.connectToHost(QHostAddress::LocalHost, relay.localPort());
  QVERIFY(client.waitForConnected(5000));
  client.write("hello");

  QTRY_COMPARE_WITH_TIMEOUT(server.received, QByteArray("hello"), 5000);
  // readAll consumes, so collect what came back
  QByteArray reply;
  QTRY_VERIFY_WITH_TIMEOUT((reply += client.readAll()) == "world", 5000);
  // the agent keeps the next connection waiting
  QTRY_COMPARE_WITH_TIMEOUT(relay.idleAgents(), 1, 5000);
}

void DualTunnelTests::localConnectionClosedWithoutAgent()
{
  DualTunnelRelay relay;
  QVERIFY(relay.listen(0, 0));

  QTcpSocket client;
  QSignalSpy closed(&client, &QTcpSocket::disconnected);
  client.connectToHost(QHostAddress::LocalHost, relay.localPort());

  QVERIFY(closed.wait(5000));
}

void DualTunnelTests::agentRetriesUntilRelayListens()
{
  const auto agentPort = freePort();
  DualTunnelAgent agent([] { return QStringLiteral("127.0.0.1"); }, agentPort, freePort());
  agent.start(100);
  QTest::qWait(300);

  DualTunnelRelay relay;
  QSignalSpy ready(&relay, &DualTunnelRelay::agentReady);
  QVERIFY(relay.listen(agentPort, 0));

  QVERIFY(ready.wait(5000));
  QCOMPARE(relay.idleAgents(), 1);
}

void DualTunnelTests::strangerOnAgentPortIsDropped()
{
  DualTunnelRelay relay;
  QVERIFY(relay.listen(0, 0));

  QTcpSocket stranger;
  QSignalSpy closed(&stranger, &QTcpSocket::disconnected);
  stranger.connectToHost(QHostAddress::LocalHost, relay.agentPort());
  QVERIFY(stranger.waitForConnected(5000));
  stranger.write("GET / HTTP/1.1\r\n\r\n");

  QVERIFY(closed.wait(5000));
  QCOMPARE(relay.idleAgents(), 0);
}

void DualTunnelTests::unknownComputerIsRefused()
{
  setDualTunnelAllowedPeers({"192.0.2.9"});
  DualTunnelRelay relay;
  QVERIFY(relay.listen(0, 0));
  QSignalSpy ready(&relay, &DualTunnelRelay::agentReady);

  QTcpSocket stranger;
  QSignalSpy closed(&stranger, &QTcpSocket::disconnected);
  stranger.connectToHost(QHostAddress::LocalHost, relay.agentPort());
  QVERIFY(stranger.waitForConnected(5000));
  stranger.write("DFTUNNEL1\n");

  QVERIFY(closed.wait(5000));
  QCOMPARE(ready.size(), 0);
  QCOMPARE(relay.idleAgents(), 0);
}

void DualTunnelTests::allowListAcceptsMappedAddress()
{
  setDualTunnelAllowedPeers({"::ffff:192.168.1.82"});
  QVERIFY(isDualTunnelPeerAllowed(QHostAddress("192.168.1.82")));
  QVERIFY(isDualTunnelPeerAllowed(QHostAddress("::ffff:192.168.1.82")));
  QVERIFY(!isDualTunnelPeerAllowed(QHostAddress("192.168.1.83")));
  setDualTunnelAllowedPeers({});
  QVERIFY(!isDualTunnelPeerAllowed(QHostAddress("192.168.1.82")));
}

void DualTunnelTests::pipeDeliversToSlowReader()
{
  // writer -> [inA | pipe | pipeOut] -> reader; the reader does not read at first, like a slow VPN.
  // The pipe pauses and resumes (backpressure); every byte must still arrive in order.
  QTcpServer server;
  QVERIFY(server.listen(QHostAddress::LocalHost, 0));
  QTcpSocket writer;
  writer.connectToHost(QHostAddress::LocalHost, server.serverPort());
  QVERIFY(server.waitForNewConnection(5000));
  auto *inA = server.nextPendingConnection();
  auto *pipeOut = new QTcpSocket();
  pipeOut->connectToHost(QHostAddress::LocalHost, server.serverPort());
  QVERIFY(server.waitForNewConnection(5000));
  auto *reader = server.nextPendingConnection();
  QVERIFY(writer.waitForConnected(5000) && pipeOut->waitForConnected(5000));
  inA->setParent(nullptr);
  pipeSockets(inA, pipeOut);

  QByteArray data(32 * 1024 * 1024, '\0');
  for (int i = 0; i < data.size(); ++i)
    data[i] = static_cast<char>(i * 31);
  writer.write(data);
  QTRY_VERIFY_WITH_TIMEOUT(writer.bytesToWrite() == 0, 10000);
  QTest::qWait(500);

  QByteArray got;
  QTRY_VERIFY_WITH_TIMEOUT((got += reader->readAll()).size() >= data.size(), 20000);
  QVERIFY(got == data);
}

QTEST_MAIN(DualTunnelTests)
