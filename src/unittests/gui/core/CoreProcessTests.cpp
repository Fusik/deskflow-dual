/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "CoreProcessTests.h"

#include "common/Constants.h"
#include "common/ExitCodes.h"
#include "common/VersionInfo.h"
#include "gui/config/ServerConfig.h"
#include "gui/core/CoreProcess.h"

#include <QCoreApplication>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QTemporaryDir>

#include <algorithm>
#include <thread>

using deskflow::gui::CoreProcess;
using deskflow::core::ProcessState;
using ProcessMode = Settings::ProcessMode;

namespace {

const auto kOrphanFlag = "DESKFLOW_TEST_ORPHAN_FLAG";

// The test copies its own executable as the core; started that way it only sits there without IPC,
// or exits like a duplicate while the "orphan" flag file exists.
int fakeCore()
{
  if (QFile::exists(qEnvironmentVariable(kOrphanFlag)))
    return s_exitDuplicate;
  std::this_thread::sleep_for(std::chrono::seconds(60));
  return s_exitSuccess;
}

QString fakeCorePath()
{
  auto path = QStringLiteral("%1/%2").arg(QCoreApplication::applicationDirPath(), kCoreBinName);
#ifdef Q_OS_WIN
  if (!path.endsWith(".exe"))
    path += ".exe";
#endif
  return path;
}

int runningCores(const CoreProcess &core)
{
  const auto processes = core.findChildren<QProcess *>();
  return static_cast<int>(std::count_if(processes.begin(), processes.end(), [](const auto *p) {
    return p->state() == QProcess::Running;
  }));
}

struct Fixture
{
  explicit Fixture(const QString &name)
      : ipcName(QStringLiteral("deskflow-test-%1-%2").arg(name).arg(QCoreApplication::applicationPid())),
        core(config)
  {
    qputenv(kOrphanFlag, dir.filePath("orphan").toUtf8());
    core.setMode(Settings::CoreMode::Client);
    core.setIpcName(ipcName);
  }

  QTemporaryDir dir;
  QString ipcName;
  ServerConfig config;
  CoreProcess core;
};

// Speaks the core IPC protocol like a core left running by an earlier GUI
class FakeOrphan : public QLocalServer
{
public:
  FakeOrphan(const QString &ipcName, const QString &flagPath, bool exits)
  {
    QFile flag(flagPath);
    if (!flag.open(QIODevice::WriteOnly))
      qFatal("cannot create orphan flag");
    flag.close();

    connect(this, &QLocalServer::newConnection, this, [this, flagPath, exits] {
      auto *socket = nextPendingConnection();
      connect(socket, &QLocalSocket::readyRead, this, [this, socket, flagPath, exits] {
        while (socket->canReadLine()) {
          const auto line = socket->readLine().trimmed();
          if (line.startsWith("hello")) {
            socket->write(QStringLiteral("hello=%1+%2\n").arg(kVersion, kVersionGitSha).toUtf8());
          } else if (line == "stop") {
            ++stops;
            if (exits)
              QFile::remove(flagPath);
            socket->write("ok\nbye\n");
          }
        }
      });
    });
    if (!listen(ipcName))
      qFatal("cannot listen");
  }

  int stops = 0;
};

} // namespace

void CoreProcessTests::initTestCase()
{
  Settings::setSettingsFile(m_settingsDir.filePath("test.conf"));
  // retries and restarts read the mode from the settings, which default to the service
  Settings::setValue(Settings::Core::ProcessMode, ProcessMode::Desktop);
  QFile::remove(fakeCorePath());
  QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), fakeCorePath()));
}

void CoreProcessTests::cleanupTestCase()
{
  QTRY_VERIFY(!QFile::exists(fakeCorePath()) || QFile::remove(fakeCorePath()));
}

void CoreProcessTests::stopRightAfterStart()
{
  Fixture f("stop");
  f.core.start(ProcessMode::Desktop);
  QCOMPARE(runningCores(f.core), 1);

  f.core.stop(ProcessMode::Desktop);
  QTRY_COMPARE_WITH_TIMEOUT(f.core.processState(), ProcessState::Stopped, 5000);
  QCOMPARE(runningCores(f.core), 0);
}

void CoreProcessTests::startWhileStopping()
{
  Fixture f("start");
  f.core.start(ProcessMode::Desktop);
  f.core.stop(ProcessMode::Desktop);
  f.core.start(ProcessMode::Desktop);

  QTest::qWait(3000);
  QCOMPARE(f.core.processState(), ProcessState::Started);
  QCOMPARE(runningCores(f.core), 1);
}

void CoreProcessTests::stopCancelsPendingStart()
{
  Fixture f("cancel");
  f.core.start(ProcessMode::Desktop);
  f.core.stop(ProcessMode::Desktop);
  f.core.start(ProcessMode::Desktop);
  f.core.stop(ProcessMode::Desktop);

  QTest::qWait(3000);
  QCOMPARE(f.core.processState(), ProcessState::Stopped);
  QCOMPARE(runningCores(f.core), 0);
}

void CoreProcessTests::restartLeavesOneProcess()
{
  Fixture f("restart");
  f.core.start(ProcessMode::Desktop);
  f.core.restart();

  QTest::qWait(3000);
  QCOMPARE(f.core.processState(), ProcessState::Started);
  QCOMPARE(runningCores(f.core), 1);
}

void CoreProcessTests::replacesOrphanedCore()
{
  Fixture f("orphan");
  FakeOrphan orphan(f.ipcName, f.dir.filePath("orphan"), true);
  f.core.start(ProcessMode::Desktop);

  QTRY_COMPARE_WITH_TIMEOUT(orphan.stops, 1, 5000);
  QTest::qWait(2000);
  QCOMPARE(f.core.processState(), ProcessState::Started);
  QCOMPARE(runningCores(f.core), 1);
}

void CoreProcessTests::givesUpWhenExistingCoreStays()
{
  Fixture f("stays");
  FakeOrphan orphan(f.ipcName, f.dir.filePath("orphan"), false);
  f.core.start(ProcessMode::Desktop);

  QTRY_COMPARE_WITH_TIMEOUT(orphan.stops, 3, 10000);
  QTest::qWait(2000);
  QCOMPARE(orphan.stops, 3);
  QCOMPARE(f.core.processState(), ProcessState::Stopped);
}

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  if (QFileInfo(app.applicationFilePath()).completeBaseName() == QFileInfo(kCoreBinName).completeBaseName())
    return fakeCore();
  CoreProcessTests tests;
  return QTest::qExec(&tests, argc, argv);
}
