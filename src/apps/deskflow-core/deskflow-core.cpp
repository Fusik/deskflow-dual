/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2025 Chris Rizzitello <sithlord48@gmail.com>
 * SPDX-FileCopyrightText: (C) 2012 - 2016, 2025 - 2026 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "CoreArgParser.h"
#include "CrashReport.h"

#include "arch/Arch.h"
#include "base/EventQueue.h"
#include "base/Log.h"
#include "common/Constants.h"
#include "common/ExitCodes.h"
#include "common/Settings.h"
#include "deskflow/ClientApp.h"
#include "deskflow/ServerApp.h"
#include "deskflow/ipc/CoreIpcServer.h"
#include "deskflow/ipc/DualRoleLink.h"
#include "deskflow/ipc/DualTunnel.h"

#if defined(Q_OS_WIN)
#include "arch/win32/ArchMiscWindows.h"
#endif

#include <QApplication>
#include <QFileInfo>
#include <QSettings>
#include <QSharedMemory>
#include <QTextStream>
#include <QThread>

void qtMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
  const auto utf8 = message.toUtf8();
  switch (type) {
  case QtDebugMsg:
    CLOG->print(context.file, context.line, CLOG_TAG_DEBUG "%s", utf8.constData());
    break;
  case QtInfoMsg:
    CLOG->print(context.file, context.line, CLOG_TAG_INFO "%s", utf8.constData());
    break;
  case QtWarningMsg:
    CLOG->print(context.file, context.line, CLOG_TAG_WARN "%s", utf8.constData());
    break;
  case QtCriticalMsg:
    CLOG->print(context.file, context.line, CLOG_TAG_ERR "%s", utf8.constData());
    break;
  case QtFatalMsg:
    CLOG->print(context.file, context.line, CLOG_TAG_CRIT "%s", utf8.constData());
    break;
  }
  if (type == QtFatalMsg) {
    abort();
  }
}

void showHelp(const CoreArgParser &parser)
{
  QTextStream(stdout) << parser.helpText();
}

App *createApp(const CoreArgParser &parser, EventQueue &events, const QString &processName)
{
  if (parser.serverMode()) {
    return new ServerApp(&events, processName);
  } else if (parser.clientMode()) {
    return new ClientApp(&events, processName);
  }
  return nullptr;
}

int main(int argc, char **argv)
{
#if defined(Q_OS_WIN)
  ArchMiscWindows::setInstanceWin32(GetModuleHandle(nullptr));
#endif
  installCrashReport();

  QApplication::setApplicationName(QStringLiteral("%1 Core").arg(kAppName));
  QApplication app(argc, argv);

  Arch arch;
  arch.init();

  Log log;
  qInstallMessageHandler(qtMessageHandler);

  CoreArgParser parser(QCoreApplication::arguments());

  // Print any parser errors
  if (!parser.errorText().isEmpty()) {
    QTextStream(stdout) << parser.errorText() << "\n";
  }

  if (parser.help()) {
    showHelp(parser);
    return s_exitSuccess;
  }

  if (parser.version()) {
    QTextStream(stdout) << parser.versionText();
    return s_exitSuccess;
  }

  // Before we check any more args we need to check for a duplicate process.
  // Create a shared memory segment with a unique key
  // This is to prevent a new instance from running if one is already running
  QSharedMemory sharedMemory(kCoreBinName);

  // Attempt to attach first and detach in order to clean up stale shm chunks
  // This can happen if the previous instance was killed or crashed
  if (sharedMemory.attach())
    sharedMemory.detach();

  // an extra instance (--new-instance, e.g. the two-way client) must not take the lock, or the
  // regular instance could not start while it runs
  if (parser.singleInstanceOnly() && !sharedMemory.create(1)) {
    LOG_WARN("an instance of deskflow core is already running");
    return s_exitDuplicate;
  }

  parser.parse();

  EventQueue events;
  const auto processName = QFileInfo(argv[0]).fileName();

  App *coreApp = createApp(parser, events, processName);

  const auto ipcServer = new deskflow::core::ipc::CoreIpcServer(&app, parser.ipcName()); // NOSONAR - Qt managed
  QObject::connect(
      ipcServer, &deskflow::core::ipc::IpcServer::stopProcessRequested, coreApp, &App::quit, Qt::DirectConnection
  );
  ipcServer->listen();

  if (parser.dualMode()) {
    using namespace deskflow::core::ipc;
    if (parser.serverMode()) {
      auto *link = new DualRoleLinkServer(dualRoleLinkName(), &app); // NOSONAR - Qt managed
      auto *serverApp = static_cast<ServerApp *>(coreApp);
      QObject::connect(link, &DualRoleLinkServer::enterReceived, &app, [serverApp] {
        serverApp->requestReturnToPrimary();
      });
      link->listen();

      // reverse tunnel: the other computer may not accept connections (no admin rights, VPN),
      // so its server is also offered through a connection this side accepts, and ours the same way
      const auto serverPort = static_cast<quint16>(Settings::value(Settings::Core::Port).toInt());
      // resolved once, before the core thread uses Settings; the agent only reads the file
      const auto settingsFile = Settings::settingsFile();
      auto *relay = new DualTunnelRelay(&app); // NOSONAR - Qt managed
      relay->listen(dualTunnelAgentPort(serverPort), dualTunnelLocalPort(serverPort));
      auto *agent = new DualTunnelAgent( // NOSONAR - Qt managed
          [settingsFile] {
            // read fresh: the GUI changes the other computer without restarting the server
            return QSettings(settingsFile, QSettings::IniFormat)
                .value(Settings::Dual::RemoteHost)
                .toString()
                .trimmed();
          },
          dualTunnelAgentPort(serverPort), serverPort, &app
      );
      agent->start();
    } else if (parser.clientMode()) {
      auto *link = new DualRoleLinkClient(dualRoleLinkName(), &app); // NOSONAR - Qt managed
      static_cast<ClientApp *>(coreApp)->setEnterCallback([link] {
        QMetaObject::invokeMethod(link, &DualRoleLinkClient::sendEnter, Qt::QueuedConnection);
      });
      link->start();
    }
  }

  QThread coreThread;
  QObject::connect(&coreThread, &QThread::finished, &app, &QApplication::quit);
  coreApp->run(coreThread);

  int exitCode = QApplication::exec();
  coreThread.wait();

  if (exitCode == s_exitSuccess) {
    exitCode = coreApp->getExitCode();
  }
  delete coreApp;

  LOG_DEBUG("core exited, code: %d", exitCode);
  // `log` is destroyed before `app`, whose children (tunnel sockets) may still print Qt warnings
  // while they are deleted: those must not reach the destroyed log (crash in Log::output on exit)
  qInstallMessageHandler(nullptr);
  return exitCode;
}
