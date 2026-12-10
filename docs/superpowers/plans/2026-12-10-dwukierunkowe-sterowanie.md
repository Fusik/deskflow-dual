# Dwukierunkowe sterowanie (dwie instancje) - plan implementacji

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Każdy z dwóch komputerów z Windows może sterować drugim swoją klawiaturą i myszą, bo na każdym działa serwer i klient Deskflow naraz, bez ping-ponga i szarpania kursora.

**Architecture:** (1) Deskflow oznacza wszystkie swoje `SendInput` znacznikiem w `dwExtraInfo`, a hook LL serwera ignoruje oznaczone zdarzenia. (2) Lokalny kanał `DualRoleLink` (QLocalSocket): klient po `enter` wysyła `ENTER`, serwer na tej samej maszynie wraca wtedy na ekran lokalny (`ServerSwitchToComputer` z nazwą ekranu głównego). (3) GUI uruchamia drugi `CoreProcess` w roli klienta z własnym plikiem ustawień i nazwą IPC.

**Tech Stack:** C++20, Qt 6.7+ (Core, Network, Widgets, Test), CMake 3.24+, MSVC (Visual Studio 2026), vcpkg (OpenSSL), Win32 API.

**Spec:** `docs/superpowers/specs/2026-12-10-dwukierunkowe-sterowanie-design.md`

## Global Constraints

- Tylko Windows. Nowy kod Win32 w `#ifdef Q_OS_WIN` / `if(WIN32)`, żeby build na innych systemach nie pękł.
- Znacznik: `kDeskflowInjectedMarker = 0x44464C57` ("DFLW").
- Nazwa kanału: `deskflow-dual-<USERNAME>`; komunikat `ENTER\n`; ponawianie połączenia co 2000 ms.
- Nazwa IPC procesu klienta: `<kCoreIpcName>-client`; domyślna nazwa IPC bez zmian (`kCoreIpcName`).
- Plik ustawień klienta: `<Settings::settingsPath()>/<kAppId>-dual-client.conf`.
- Tryb dwukierunkowy tylko dla `ProcessMode::Desktop` (bez daemona).
- Tryb jednokierunkowy (opcja wyłączona) musi działać dokładnie jak dziś.
- Styl kodu: jak w repo (clang-format z repo, nagłówki SPDX `GPL-2.0-only WITH LicenseRef-OpenSSL-Exception` w plikach `src/lib`, `MIT` w CMake).
- Commity na gałęzi `dual-control`, końcówka wiadomości: `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Nie otwierać PR-ów ani issues w repo `deskflow/deskflow` (AGENTS.md).

---

## Mapa plików

| Plik | Zmiana | Odpowiedzialność |
|---|---|---|
| `src/lib/platform/MSWindowsInjectMarker.h` | nowy | stała znacznika + `isDeskflowInjected()` |
| `src/lib/platform/MSWindowsDesks.cpp` | zmiana | znacznik w `send_keyboard_input`, `send_mouse_input` |
| `src/lib/platform/MSWindowsComputer.cpp` | zmiana | znacznik w `fakeLocalKey` |
| `src/lib/platform/MSWindowsHook.cpp` | zmiana | filtr znacznika w `keyboardLLHook`, `mouseLLHook` |
| `src/unittests/platform/MSWindowsInjectMarkerTests.*` | nowy | test filtra |
| `src/apps/deskflow-core/CoreArgs.h`, `CoreArgParser.*` | zmiana | opcja `--ipc-name` |
| `src/lib/deskflow/ipc/CoreIpcServer.*` | zmiana | nazwa w konstruktorze |
| `src/lib/gui/ipc/CoreIpcClient.*` | zmiana | nazwa w konstruktorze |
| `src/unittests/apps/CoreArgParserTests.*` | nowy | test `--ipc-name` |
| `src/lib/deskflow/ipc/DualRoleLink.*` | nowy | `DualRoleLinkServer`, `DualRoleLinkClient` |
| `src/unittests/deskflow/DualRoleLinkTests.*` | nowy | test kanału |
| `src/lib/server/Server.*`, `src/lib/deskflow/ServerApp.*` | zmiana | `requestReturnToPrimary()` |
| `src/lib/client/Client.*`, `src/lib/deskflow/ClientApp.*` | zmiana | callback po `enter` |
| `src/apps/deskflow-core/deskflow-core.cpp` | zmiana | spięcie kanału z rolą |
| `src/lib/gui/core/DualClientSettings.*` | nowy | generowanie pliku ustawień klienta |
| `src/unittests/gui/core/DualClientSettingsTests.*` | nowy | test generatora |
| `src/lib/gui/core/CoreProcess.*` | zmiana | `setIpcName`, `setExtraArgs` |
| `src/lib/common/Settings.*` | zmiana | klucze `dual/enabled`, `dual/remoteHost` |
| `src/lib/gui/dialogs/SettingsDialog.*` | zmiana | sekcja "Tryb dwukierunkowy" |
| `src/lib/gui/MainWindow.*` | zmiana | drugi `CoreProcess`, fingerprint, status |

---

### Task 1: Środowisko buildu i build bazowy

**Files:** brak zmian w kodzie (tylko narzędzia na komputerze).

**Interfaces:**
- Produces: działający katalog `build/` i polecenia buildu/testów używane we wszystkich kolejnych zadaniach.

- [ ] **Step 1: Zainstaluj Qt 6.8 MSVC**

Instalator online Qt (https://www.qt.io/download-qt-installer), komponent `Qt 6.8.x -> MSVC 2022 64-bit` (zgodny binarnie z VS 2026). Ścieżka docelowa `C:\Qt`.

Dodaj do PATH użytkownika: `C:\Qt\6.8.3\msvc2022_64\bin` (wersję dopasuj do zainstalowanej).

- [ ] **Step 2: Zainstaluj vcpkg**

```powershell
git clone https://github.com/microsoft/vcpkg C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat -disableMetrics
```

- [ ] **Step 3: Skonfiguruj projekt**

W "Developer PowerShell for VS 2026" (ma `cmake`, `ninja`, `cl` w PATH):

```powershell
cd C:\Users\WF\source\Deskflow_clone
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DBUILD_INSTALLER=OFF
```

Expected: `-- Building deskflow-1.27...` i `-- Generating done`. Pierwsza konfiguracja buduje OpenSSL przez vcpkg (10-20 min).

- [ ] **Step 4: Zbuduj i uruchom testy bazowe**

```powershell
cmake --build build
ctest --test-dir build --output-on-failure
```

Expected: build OK, wszystkie testy PASS. Zapisz liczbę testów - to punkt odniesienia. Jeśli jakiś test pada już na czystym `main`, zanotuj jego nazwę w `docs/superpowers/plans/baseline-failures.txt` i nie naprawiaj go.

- [ ] **Step 5: Sprawdź, że aplikacja startuje**

```powershell
.\build\bin\deskflow.exe
```

Expected: okno Deskflow. Zamknij je. Jeśli brakuje DLL Qt: `windeployqt .\build\bin\deskflow.exe`.

- [ ] **Step 6: Commit (tylko jeśli powstał baseline-failures.txt)**

```powershell
git add docs/superpowers/plans/baseline-failures.txt
git commit -m "docs: lista testów padających na czystym main"
```

---

### Task 2: Znacznik zdarzeń Deskflow i filtr w hooku

**Files:**
- Create: `src/lib/platform/MSWindowsInjectMarker.h`
- Modify: `src/lib/platform/CMakeLists.txt` (lista `PLATFORM_SOURCES` w bloku `if(WIN32)`, linia ~36)
- Modify: `src/lib/platform/MSWindowsDesks.cpp:84-107`
- Modify: `src/lib/platform/MSWindowsComputer.cpp:1688-1698`
- Modify: `src/lib/platform/MSWindowsHook.cpp:479-490` i `:626-636`
- Test: `src/unittests/platform/MSWindowsInjectMarkerTests.h`, `.cpp`, `src/unittests/platform/CMakeLists.txt`

**Interfaces:**
- Produces: `deskflow::platform::kDeskflowInjectedMarker` (`uintptr_t`), `constexpr bool deskflow::platform::isDeskflowInjected(uintptr_t extraInfo)`, `constexpr bool deskflow::platform::shouldSkipInHook(uintptr_t extraInfo, unsigned long vkCode, unsigned long bracketVk)`.

- [ ] **Step 1: Napisz test**

`src/unittests/platform/MSWindowsInjectMarkerTests.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class MSWindowsInjectMarkerTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void markerIsDflw();
  void markedEventIsDeskflow();
  void unmarkedEventIsNotDeskflow();
  void bracketKeyIsNeverSkipped();
  void markedNormalKeyIsSkipped();
};
```

`src/unittests/platform/MSWindowsInjectMarkerTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "MSWindowsInjectMarkerTests.h"

#include "platform/MSWindowsInjectMarker.h"

using namespace deskflow::platform;

void MSWindowsInjectMarkerTests::markerIsDflw()
{
  QCOMPARE(kDeskflowInjectedMarker, static_cast<uintptr_t>(0x44464C57));
}

void MSWindowsInjectMarkerTests::markedEventIsDeskflow()
{
  QVERIFY(isDeskflowInjected(kDeskflowInjectedMarker));
}

void MSWindowsInjectMarkerTests::unmarkedEventIsNotDeskflow()
{
  QVERIFY(!isDeskflowInjected(0));
  QVERIFY(!isDeskflowInjected(0x12345678));
}

void MSWindowsInjectMarkerTests::bracketKeyIsNeverSkipped()
{
  constexpr unsigned long bracketVk = 0xFF;
  QVERIFY(!shouldSkipInHook(kDeskflowInjectedMarker, bracketVk, bracketVk));
}

void MSWindowsInjectMarkerTests::markedNormalKeyIsSkipped()
{
  constexpr unsigned long bracketVk = 0xFF;
  constexpr unsigned long vkA = 0x41;
  QVERIFY(shouldSkipInHook(kDeskflowInjectedMarker, vkA, bracketVk));
  QVERIFY(!shouldSkipInHook(0, vkA, bracketVk));
}

QTEST_MAIN(MSWindowsInjectMarkerTests)
```

W `src/unittests/platform/CMakeLists.txt`, w bloku `if (WIN32)` pod `MSWindowsClipboardTests`:

```cmake
  create_test(
    NAME MSWindowsInjectMarkerTests
    DEPENDS platform
    LIBS base arch
    SOURCE MSWindowsInjectMarkerTests.cpp
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/platform"
  )
```

- [ ] **Step 2: Uruchom test - ma nie przejść**

```powershell
cmake --build build --target MSWindowsInjectMarkerTests
```

Expected: błąd kompilacji `cannot open include file 'platform/MSWindowsInjectMarker.h'`.

- [ ] **Step 3: Utwórz nagłówek**

`src/lib/platform/MSWindowsInjectMarker.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstdint>

namespace deskflow::platform {

//! Value put in INPUT::dwExtraInfo of every event Deskflow injects ("DFLW")
inline constexpr uintptr_t kDeskflowInjectedMarker = 0x44464C57;

constexpr bool isDeskflowInjected(uintptr_t extraInfo)
{
  return extraInfo == kDeskflowInjectedMarker;
}

//! Hook should pass the event through unprocessed: it was injected by
//! Deskflow and is not the fake-input bracket key the hook itself relies on.
constexpr bool shouldSkipInHook(uintptr_t extraInfo, unsigned long vkCode, unsigned long bracketVk)
{
  return isDeskflowInjected(extraInfo) && vkCode != bracketVk;
}

} // namespace deskflow::platform
```

Dodaj `MSWindowsInjectMarker.h` do `PLATFORM_SOURCES` w bloku `if(WIN32)` w `src/lib/platform/CMakeLists.txt` (alfabetycznie, po `MSWindowsHook.h`).

- [ ] **Step 4: Uruchom test - ma przejść**

```powershell
cmake --build build --target MSWindowsInjectMarkerTests
ctest --test-dir build -R MSWindowsInjectMarkerTests --output-on-failure
```

Expected: `100% tests passed`.

- [ ] **Step 5: Oznacz wstrzykiwane zdarzenia**

`src/lib/platform/MSWindowsDesks.cpp` - dodaj include na górze (przy innych `platform/`):

```cpp
#include "platform/MSWindowsInjectMarker.h"
```

W `send_keyboard_input` zamień `inp.ki.dwExtraInfo = 0;` na:

```cpp
  inp.ki.dwExtraInfo = deskflow::platform::kDeskflowInjectedMarker;
```

W `send_mouse_input` zamień `inp.mi.dwExtraInfo = 0;` na:

```cpp
  inp.mi.dwExtraInfo = deskflow::platform::kDeskflowInjectedMarker;
```

`src/lib/platform/MSWindowsComputer.cpp` - ten sam include, a w `fakeLocalKey` zamień `input.ki.dwExtraInfo = 0;` na:

```cpp
  input.ki.dwExtraInfo = deskflow::platform::kDeskflowInjectedMarker;
```

Sprawdź, czy zostały inne miejsca wstrzykiwania:

```powershell
rg -n "SendInput|mouse_event|keybd_event" src/lib/platform
```

Expected: tylko trzy `SendInput` (zmienione wyżej) i komentarze. Jeśli pojawi się `mouse_event(` albo `keybd_event(` w kodzie (nie w komentarzu), przekaż `deskflow::platform::kDeskflowInjectedMarker` jako ostatni argument (`dwExtraInfo`).

- [ ] **Step 6: Filtr w hooku**

`src/lib/platform/MSWindowsHook.cpp` - include `#include "platform/MSWindowsInjectMarker.h"` po `#include "platform/MSWindowsHook.h"`.

W `keyboardLLHook`, zaraz po `KBDLLHOOKSTRUCT *info = ...;` dodaj:

```cpp
    if (deskflow::platform::shouldSkipInHook(info->dwExtraInfo, info->vkCode, DESKFLOW_HOOK_FAKE_INPUT_VIRTUAL_KEY)) {
      return CallNextHookEx(g_keyboardLL, code, wParam, lParam);
    }
```

W `mouseLLHook`, zaraz po `MSLLHOOKSTRUCT *info = ...;` dodaj:

```cpp
    if (deskflow::platform::isDeskflowInjected(info->dwExtraInfo)) {
      return CallNextHookEx(g_mouseLL, code, wParam, lParam);
    }
```

Dlaczego wyjątek dla klawisza-nawiasu: `keyboardHookHandler` (linia ~344) używa wstrzykiwanego klawisza `DESKFLOW_HOOK_FAKE_INPUT_VIRTUAL_KEY` jako sygnału start/stop i go połyka. Gdyby filtr go przepuścił, trafiłby do aplikacji.

- [ ] **Step 7: Build całości i testy**

```powershell
cmake --build build
ctest --test-dir build --output-on-failure
```

Expected: build OK, testy PASS (jak w bazie z Task 1).

- [ ] **Step 8: Commit**

```powershell
git add src/lib/platform src/unittests/platform
git commit -m "feat(win): oznaczaj wstrzykiwane zdarzenia i ignoruj je w hooku serwera"
```

---

### Task 3: Opcja `--ipc-name` dla deskflow-core

**Files:**
- Modify: `src/apps/deskflow-core/CoreArgs.h`
- Modify: `src/apps/deskflow-core/CoreArgParser.h`, `CoreArgParser.cpp`
- Modify: `src/lib/deskflow/ipc/CoreIpcServer.h:23`, `CoreIpcServer.cpp:18`
- Modify: `src/lib/gui/ipc/CoreIpcClient.h:20`, `CoreIpcClient.cpp:15`
- Modify: `src/apps/deskflow-core/deskflow-core.cpp:124`
- Test: `src/unittests/apps/CoreArgParserTests.h`, `.cpp`, `src/unittests/apps/CMakeLists.txt`, `src/unittests/CMakeLists.txt`

**Interfaces:**
- Produces: `QString CoreArgParser::ipcName() const` (domyślnie `kCoreIpcName`); `CoreIpcServer(QObject *parent, const QString &name = kCoreIpcName)`; `CoreIpcClient(QObject *parent = nullptr, const QString &name = kCoreIpcName)`.

- [ ] **Step 1: Napisz test**

`src/unittests/apps/CoreArgParserTests.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class CoreArgParserTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void ipcNameDefault();
  void ipcNameOverride();
};
```

`src/unittests/apps/CoreArgParserTests.cpp`:

```cpp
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

QTEST_MAIN(CoreArgParserTests)
```

`src/unittests/apps/CMakeLists.txt`:

```cmake
# SPDX-FileCopyrightText: (C) 2026 Deskflow Developers
# SPDX-License-Identifier: MIT

create_test(
  NAME CoreArgParserTests
  DEPENDS common
  SOURCE CoreArgParserTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/apps/deskflow-core"
)
target_sources(CoreArgParserTests PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/deskflow-core/CoreArgParser.cpp)
target_include_directories(CoreArgParserTests PRIVATE ${CMAKE_SOURCE_DIR}/src/apps/deskflow-core)
```

W `src/unittests/CMakeLists.txt` dodaj `add_subdirectory(apps)` przy innych `add_subdirectory`.

Uwaga: jeśli linker zgłosi brakujące symbole z `CoreArgParser.cpp` (np. `kDisplayVersion`), dodaj bibliotekę, która je definiuje, do `LIBS` (`rg -n "kDisplayVersion" src/lib` pokaże gdzie).

- [ ] **Step 2: Uruchom test - ma nie przejść**

```powershell
cmake -S . -B build
cmake --build build --target CoreArgParserTests
```

Expected: błąd kompilacji `'ipcName': is not a member of 'CoreArgParser'`.

- [ ] **Step 3: Implementacja**

`CoreArgs.h` - dodaj opcję i dopisz ją do `options`:

```cpp
  inline static const auto ipcNameOption =
      QCommandLineOption("ipc-name", "name of the local ipc server used to talk to the gui", "name");

  inline static const auto options = {helpOption, versionOption, multiInstanceOption, configOption, ipcNameOption};
```

`CoreArgParser.h` - w sekcji `public:` po `singleInstanceOnly()`:

```cpp
  QString ipcName() const;
```

`CoreArgParser.cpp` - na końcu pliku (dodaj `#include "common/Constants.h"`, jeśli go nie ma):

```cpp
QString CoreArgParser::ipcName() const
{
  if (m_parser.isSet(CoreArgs::ipcNameOption))
    return m_parser.value(CoreArgs::ipcNameOption);
  return QString(kCoreIpcName);
}
```

`CoreIpcServer.h`:

```cpp
  explicit CoreIpcServer(QObject *parent, const QString &name = kCoreIpcName);
```

(dodaj `#include "common/Constants.h"` w nagłówku, jeśli brak)

`CoreIpcServer.cpp:18`:

```cpp
CoreIpcServer::CoreIpcServer(QObject *parent, const QString &name) : IpcServer(parent, name, QStringLiteral("core"))
```

`CoreIpcClient.h`:

```cpp
  explicit CoreIpcClient(QObject *parent = nullptr, const QString &name = kCoreIpcName);
```

`CoreIpcClient.cpp:15`:

```cpp
CoreIpcClient::CoreIpcClient(QObject *parent, const QString &name) : IpcClient(parent, name, QStringLiteral("core"))
```

`deskflow-core.cpp:124`:

```cpp
  const auto ipcServer = new deskflow::core::ipc::CoreIpcServer(&app, parser.ipcName()); // NOSONAR - Qt managed
```

- [ ] **Step 4: Testy**

```powershell
cmake --build build
ctest --test-dir build --output-on-failure
.\build\bin\deskflow-core.exe --help
```

Expected: testy PASS, w pomocy widać `--ipc-name <name>`.

- [ ] **Step 5: Commit**

```powershell
git add src/apps/deskflow-core src/lib/deskflow/ipc src/lib/gui/ipc src/unittests
git commit -m "feat(core): opcja --ipc-name dla wielu instancji"
```

---

### Task 4: Kanał lokalny DualRoleLink

**Files:**
- Create: `src/lib/deskflow/ipc/DualRoleLink.h`, `DualRoleLink.cpp`
- Modify: `src/lib/deskflow/CMakeLists.txt` (lista z `ipc/CoreIpcServer.cpp`, linia ~88)
- Test: `src/unittests/deskflow/DualRoleLinkTests.h`, `.cpp`, `src/unittests/deskflow/CMakeLists.txt`

**Interfaces:**
- Produces (namespace `deskflow::core::ipc`):
  - `QString dualRoleLinkName()` - `deskflow-dual-<USERNAME>`,
  - `class DualRoleLinkServer : QObject { explicit DualRoleLinkServer(const QString &name, QObject *parent = nullptr); bool listen(); Q_SIGNAL void enterReceived(); }`,
  - `class DualRoleLinkClient : QObject { explicit DualRoleLinkClient(const QString &name, QObject *parent = nullptr, int retryMs = 2000); void start(); bool isConnected() const; Q_SLOT void sendEnter(); }`.

- [ ] **Step 1: Napisz test**

`src/unittests/deskflow/DualRoleLinkTests.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class DualRoleLinkTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void nameContainsUser();
  void enterReachesServer();
  void clientConnectsWhenServerStartsLater();
};
```

`src/unittests/deskflow/DualRoleLinkTests.cpp`:

```cpp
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
```

W `src/unittests/deskflow/CMakeLists.txt` dopisz:

```cmake
create_test(
  NAME DualRoleLinkTests
  DEPENDS app
  LIBS arch base io ${extra_libs}
  SOURCE DualRoleLinkTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/deskflow"
)
```

- [ ] **Step 2: Uruchom test - ma nie przejść**

```powershell
cmake -S . -B build
cmake --build build --target DualRoleLinkTests
```

Expected: błąd kompilacji, brak `deskflow/ipc/DualRoleLink.h`.

- [ ] **Step 3: Implementacja**

`src/lib/deskflow/ipc/DualRoleLink.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QObject>
#include <QTimer>

class QLocalServer;
class QLocalSocket;

namespace deskflow::core::ipc {

//! Local channel name shared by the server and client core of one user
QString dualRoleLinkName();

//! Runs in the server-role core; emits enterReceived when the local client got the cursor
class DualRoleLinkServer : public QObject
{
  Q_OBJECT
public:
  explicit DualRoleLinkServer(const QString &name, QObject *parent = nullptr);
  bool listen();

Q_SIGNALS:
  void enterReceived();

private:
  void onNewConnection();
  QString m_name;
  QLocalServer *m_server = nullptr;
};

//! Runs in the client-role core; tells the local server that the cursor arrived here
class DualRoleLinkClient : public QObject
{
  Q_OBJECT
public:
  explicit DualRoleLinkClient(const QString &name, QObject *parent = nullptr, int retryMs = 2000);
  void start();
  bool isConnected() const;

public Q_SLOTS:
  void sendEnter();

private:
  void tryConnect();
  QString m_name;
  QLocalSocket *m_socket = nullptr;
  QTimer m_retryTimer;
};

} // namespace deskflow::core::ipc
```

`src/lib/deskflow/ipc/DualRoleLink.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualRoleLink.h"

#include "base/Log.h"

#include <QLocalServer>
#include <QLocalSocket>

namespace deskflow::core::ipc {

namespace {
const QByteArray kEnterMessage = QByteArrayLiteral("ENTER\n");
}

QString dualRoleLinkName()
{
  return QStringLiteral("deskflow-dual-%1").arg(qEnvironmentVariable("USERNAME", QStringLiteral("user")));
}

DualRoleLinkServer::DualRoleLinkServer(const QString &name, QObject *parent)
    : QObject(parent),
      m_name(name),
      m_server(new QLocalServer(this))
{
  connect(m_server, &QLocalServer::newConnection, this, &DualRoleLinkServer::onNewConnection);
}

bool DualRoleLinkServer::listen()
{
  QLocalServer::removeServer(m_name);
  if (!m_server->listen(m_name)) {
    LOG_WARN("dual role link failed to listen on: %s", qPrintable(m_name));
    return false;
  }
  LOG_DEBUG("dual role link listening on: %s", qPrintable(m_name));
  return true;
}

void DualRoleLinkServer::onNewConnection()
{
  while (auto *socket = m_server->nextPendingConnection()) {
    connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
      while (socket->canReadLine()) {
        if (socket->readLine() == kEnterMessage) {
          LOG_DEBUG("dual role link: local client entered");
          Q_EMIT enterReceived();
        }
      }
    });
  }
}

DualRoleLinkClient::DualRoleLinkClient(const QString &name, QObject *parent, int retryMs)
    : QObject(parent),
      m_name(name),
      m_socket(new QLocalSocket(this))
{
  m_retryTimer.setInterval(retryMs);
  connect(&m_retryTimer, &QTimer::timeout, this, &DualRoleLinkClient::tryConnect);
  connect(m_socket, &QLocalSocket::connected, &m_retryTimer, &QTimer::stop);
  connect(m_socket, &QLocalSocket::disconnected, &m_retryTimer, qOverload<>(&QTimer::start));
  connect(m_socket, &QLocalSocket::errorOccurred, this, [this] {
    if (!m_retryTimer.isActive())
      m_retryTimer.start();
  });
}

void DualRoleLinkClient::start()
{
  tryConnect();
}

bool DualRoleLinkClient::isConnected() const
{
  return m_socket->state() == QLocalSocket::ConnectedState;
}

void DualRoleLinkClient::sendEnter()
{
  if (!isConnected()) {
    LOG_WARN("dual role link not connected, local server not told about enter");
    return;
  }
  m_socket->write(kEnterMessage);
  m_socket->flush();
}

void DualRoleLinkClient::tryConnect()
{
  if (m_socket->state() != QLocalSocket::UnconnectedState)
    return;
  m_socket->connectToServer(m_name);
}

} // namespace deskflow::core::ipc
```

W `src/lib/deskflow/CMakeLists.txt` pod `ipc/CoreIpcServer.h` dopisz:

```cmake
  ipc/DualRoleLink.cpp
  ipc/DualRoleLink.h
```

- [ ] **Step 4: Testy**

```powershell
cmake --build build --target DualRoleLinkTests
ctest --test-dir build -R DualRoleLinkTests --output-on-failure
```

Expected: `100% tests passed`.

- [ ] **Step 5: Commit**

```powershell
git add src/lib/deskflow src/unittests/deskflow
git commit -m "feat(core): lokalny kanał DualRoleLink"
```

---

### Task 5: Spięcie ról w deskflow-core

**Files:**
- Modify: `src/lib/server/Server.h` (sekcja public, obok `jumpToComputer` linia ~228 jest private - nowa metoda w public), `src/lib/server/Server.cpp`
- Modify: `src/lib/deskflow/ServerApp.h`, `ServerApp.cpp`
- Modify: `src/lib/client/Client.h:175`, `src/lib/client/Client.cpp:219-229`
- Modify: `src/lib/deskflow/ClientApp.h`, `ClientApp.cpp` (funkcja `openClient`)
- Modify: `src/apps/deskflow-core/CoreArgs.h`, `CoreArgParser.*` (opcja `--dual`)
- Modify: `src/apps/deskflow-core/deskflow-core.cpp:122-128`

**Interfaces:**
- Consumes: `DualRoleLinkServer`, `DualRoleLinkClient`, `dualRoleLinkName()` z Task 4; `CoreArgParser::ipcName()` z Task 3.
- Produces: `void Server::requestReturnToPrimary()` (bezpieczne z innego wątku); `void ServerApp::requestReturnToPrimary()`; `void Client::setEnterCallback(std::function<void()>)`; `void ClientApp::setEnterCallback(std::function<void()>)`; `bool CoreArgParser::dualMode() const`; opcja CLI `--dual`.

Wątki: `Server`/`Client` żyją w `coreThread` (pętla `EventQueue`), kanał w wątku głównym Qt. `EventQueue::addEvent` jest chroniony mutexem (`src/lib/base/EventQueue.cpp:217`), więc `requestReturnToPrimary` tylko wrzuca zdarzenie. Callback klienta przechodzi do wątku Qt przez `QMetaObject::invokeMethod(..., Qt::QueuedConnection)`.

Ten fragment nie ma testu jednostkowego (wymagałby pełnego `Server` z ekranem). Weryfikacja: test ręczny w Task 8 (scenariusz 2) i log `dual role link: local client entered`.

- [ ] **Step 1: Server::requestReturnToPrimary**

`Server.h`, w sekcji `public:` (np. pod deklaracjami innych metod publicznych):

```cpp
  //! Thread safe: asks the server to bring the cursor back to the primary computer
  void requestReturnToPrimary();
```

`Server.cpp`, obok `handleSwitchToComputerEvent`:

```cpp
void Server::requestReturnToPrimary()
{
  auto *info = new SwitchToComputerInfo(m_primaryClient->getName());
  m_events->addEvent(Event(EventTypes::ServerSwitchToComputer, m_inputFilter, info));
}
```

`requestReturnToPrimary` celowo nie czyta `m_active` (jest z innego wątku). Gdy kursor już jest na ekranie głównym, zdarzenie trzeba odrzucić w wątku serwera. W `handleSwitchToComputerEvent`, w gałęzi `else`, przed `jumpToComputer(index->second);` dodaj:

```cpp
    if (index->second == m_active) {
      LOG_DEBUG("already on computer \"%s\", not switching", info->m_computer.c_str());
      return;
    }
```

Nie zmienia to zachowania skrótu "switch to computer" dla innego ekranu niż aktywny.

- [ ] **Step 2: ServerApp::requestReturnToPrimary**

`ServerApp.h`, sekcja public:

```cpp
  void requestReturnToPrimary();
```

`ServerApp.cpp`:

```cpp
void ServerApp::requestReturnToPrimary()
{
  if (auto *server = m_server) {
    server->requestReturnToPrimary();
  } else {
    LOG_DEBUG("dual role link: no server yet, ignoring enter");
  }
}
```

- [ ] **Step 3: Callback po enter w Client**

`Client.h` - `#include <functional>` przy includach; w sekcji public:

```cpp
  void setEnterCallback(std::function<void()> callback)
  {
    m_enterCallback = std::move(callback);
  }
```

w sekcji private:

```cpp
  std::function<void()> m_enterCallback;
```

`Client.cpp`, na końcu `Client::enter` (po `m_computer->enter(mask);`):

```cpp
  if (m_enterCallback) {
    m_enterCallback();
  }
```

`ClientApp.h` - `#include <functional>`; public:

```cpp
  void setEnterCallback(std::function<void()> callback)
  {
    m_enterCallback = std::move(callback);
  }
```

private:

```cpp
  std::function<void()> m_enterCallback;
```

`ClientApp.cpp`, w `ClientApp::openClient` zaraz po utworzeniu obiektu `Client` (zmienna zwracana z funkcji):

```cpp
  client->setEnterCallback(m_enterCallback);
```

(nazwę zmiennej dopasuj do kodu w `openClient`.)

- [ ] **Step 4: Opcja --dual**

Tryb dwukierunkowy musi być jawny, żeby zwykły serwer nie otwierał kanału. `CoreArgs.h`:

```cpp
  inline static const auto dualOption =
      QCommandLineOption("dual", "two-way mode: coordinate with the other role running on this computer");

  inline static const auto options = {helpOption, versionOption, multiInstanceOption, configOption, ipcNameOption, dualOption};
```

`CoreArgParser.h` public: `bool dualMode() const;` - `CoreArgParser.cpp`:

```cpp
bool CoreArgParser::dualMode() const
{
  return m_parser.isSet(CoreArgs::dualOption);
}
```

Dopisz do `CoreArgParserTests` (z Task 3) slot `dualModeFlag()`:

```cpp
void CoreArgParserTests::dualModeFlag()
{
  QVERIFY(!CoreArgParser({"deskflow-core", "server"}).dualMode());
  QVERIFY(CoreArgParser({"deskflow-core", "server", "--dual"}).dualMode());
}
```

(deklaracja slotu w `CoreArgParserTests.h`.)

- [ ] **Step 5: Spięcie w main**

`deskflow-core.cpp` - includy:

```cpp
#include "deskflow/ClientApp.h"
#include "deskflow/ServerApp.h"
#include "deskflow/ipc/DualRoleLink.h"
```

Po linii `ipcServer->listen();` (przed `QThread coreThread;`):

```cpp
  if (parser.dualMode()) {
    using namespace deskflow::core::ipc;
    if (parser.serverMode()) {
      auto *link = new DualRoleLinkServer(dualRoleLinkName(), &app); // NOSONAR - Qt managed
      auto *serverApp = static_cast<ServerApp *>(coreApp);
      QObject::connect(link, &DualRoleLinkServer::enterReceived, &app, [serverApp] {
        serverApp->requestReturnToPrimary();
      });
      link->listen();
    } else if (parser.clientMode()) {
      auto *link = new DualRoleLinkClient(dualRoleLinkName(), &app); // NOSONAR - Qt managed
      static_cast<ClientApp *>(coreApp)->setEnterCallback([link] {
        QMetaObject::invokeMethod(link, &DualRoleLinkClient::sendEnter, Qt::QueuedConnection);
      });
      link->start();
    }
  }
```

- [ ] **Step 6: Build i testy**

```powershell
cmake --build build
ctest --test-dir build --output-on-failure
```

Expected: build OK, testy PASS.

- [ ] **Step 7: Szybki test ręczny na jednym komputerze**

Terminal 1: `.\build\bin\deskflow-core.exe server --dual --new-instance` (wymaga istniejącej konfiguracji serwera z GUI).
Terminal 2: `.\build\bin\deskflow-core.exe client --dual --new-instance --ipc-name deskflow-core-client`.

Expected w logu serwera: `dual role link listening on: deskflow-dual-<user>`. Klient nie musi się połączyć z drugim komputerem - sprawdzamy tylko start obu procesów bez błędów IPC. Zakończ oba Ctrl+C.

- [ ] **Step 8: Commit**

```powershell
git add src/lib/server src/lib/client src/lib/deskflow src/apps/deskflow-core src/unittests/apps
git commit -m "feat(core): tryb --dual - klient po enter oddaje kursor lokalnemu serwerowi"
```

---

### Task 6: Ustawienia i plik ustawień drugiego procesu

**Files:**
- Modify: `src/lib/common/Settings.h` (nowa struktura `Dual` obok `struct Client`, linia ~37), `src/lib/common/Settings.cpp` (lista kluczy ~linia 280-330, `defaultValue`)
- Create: `src/lib/gui/core/DualClientSettings.h`, `.cpp`
- Modify: `src/lib/gui/CMakeLists.txt` (obok `core/CoreProcess.cpp`)
- Modify: `src/lib/gui/core/CoreProcess.h`, `.cpp`
- Test: `src/unittests/gui/core/DualClientSettingsTests.h`, `.cpp`, `src/unittests/gui/core/CMakeLists.txt`

**Interfaces:**
- Produces: `Settings::Dual::Enabled` (`"dual/enabled"`, domyślnie `false`), `Settings::Dual::RemoteHost` (`"dual/remoteHost"`, domyślnie `""`); `QString deskflow::gui::dualClientSettingsFile()`; `bool deskflow::gui::writeDualClientSettings(const QString &source, const QString &target, const QString &remoteHost)`; `void CoreProcess::setIpcName(const QString &)`; `void CoreProcess::setExtraArgs(const QStringList &)`.

- [ ] **Step 1: Napisz test**

`src/unittests/gui/core/DualClientSettingsTests.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QTest>

class DualClientSettingsTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void copiesAndOverrides();
  void failsOnMissingSource();
};
```

`src/unittests/gui/core/DualClientSettingsTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "DualClientSettingsTests.h"

#include "common/Settings.h"
#include "gui/core/DualClientSettings.h"

#include <QSettings>
#include <QTemporaryDir>

void DualClientSettingsTests::copiesAndOverrides()
{
  QTemporaryDir dir;
  const auto source = dir.filePath("main.conf");
  const auto target = dir.filePath("dual.conf");
  {
    QSettings s(source, QSettings::IniFormat);
    s.setValue(Settings::Core::ComputerName, "pc-a");
    s.setValue(Settings::Core::CoreMode, "server");
    s.setValue(Settings::Log::ToFile, true);
    s.setValue(Settings::Client::RemoteHost, "old-host");
  }

  QVERIFY(deskflow::gui::writeDualClientSettings(source, target, "pc-b"));

  QSettings t(target, QSettings::IniFormat);
  QCOMPARE(t.value(Settings::Core::ComputerName).toString(), QStringLiteral("pc-a"));
  QCOMPARE(t.value(Settings::Client::RemoteHost).toString(), QStringLiteral("pc-b"));
  QCOMPARE(t.value(Settings::Log::ToFile).toBool(), false);
}

void DualClientSettingsTests::failsOnMissingSource()
{
  QTemporaryDir dir;
  QVERIFY(!deskflow::gui::writeDualClientSettings(dir.filePath("nope.conf"), dir.filePath("dual.conf"), "pc-b"));
}

QTEST_MAIN(DualClientSettingsTests)
```

W `src/unittests/gui/core/CMakeLists.txt` dopisz:

```cmake
create_test(
  NAME DualClientSettingsTests
  DEPENDS gui
  SOURCE DualClientSettingsTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/gui"
)
```

- [ ] **Step 2: Uruchom test - ma nie przejść**

```powershell
cmake -S . -B build
cmake --build build --target DualClientSettingsTests
```

Expected: błąd kompilacji, brak `gui/core/DualClientSettings.h`.

- [ ] **Step 3: Klucze ustawień**

`Settings.h`, nowa struktura obok `struct Client`:

```cpp
  struct Dual
  {
    inline static const auto Enabled = QStringLiteral("dual/enabled");
    inline static const auto RemoteHost = QStringLiteral("dual/remoteHost");
  };
```

`Settings.cpp` - dopisz `, Dual::Enabled` i `, Dual::RemoteHost` do listy poprawnych kluczy (tej z `Client::RemoteHost`, `Core::CoreMode` ...), oraz w `Settings::defaultValue` przed końcowym `return`:

```cpp
  if (key == Dual::Enabled)
    return false;

  if (key == Dual::RemoteHost)
    return QString();
```

- [ ] **Step 4: Generator pliku**

`src/lib/gui/core/DualClientSettings.h`:

```cpp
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
```

`src/lib/gui/core/DualClientSettings.cpp`:

```cpp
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

} // namespace deskflow::gui
```

W `src/lib/gui/CMakeLists.txt` obok `core/CoreProcess.cpp` / `.h` dopisz `core/DualClientSettings.cpp` i `core/DualClientSettings.h`.

- [ ] **Step 5: Test generatora**

```powershell
cmake --build build --target DualClientSettingsTests
ctest --test-dir build -R DualClientSettingsTests --output-on-failure
```

Expected: `100% tests passed`.

- [ ] **Step 6: CoreProcess - nazwa IPC i dodatkowe argumenty**

`CoreProcess.h`, w sekcji `// setters`:

```cpp
  void setIpcName(const QString &name)
  {
    m_ipcName = name;
  }
  void setExtraArgs(const QStringList &args)
  {
    m_extraArgs = args;
  }
```

pola prywatne (dodaj `#include "common/Constants.h"`, jeśli brak):

```cpp
  QString m_ipcName = kCoreIpcName;
  QStringList m_extraArgs;
```

`CoreProcess.cpp`:
- w `start()` zamień `QStringList args = {coreMode};` na:

```cpp
  QStringList args = {coreMode};
  args.append(m_extraArgs);
```

- w lambdzie łączącej IPC zamień `m_coreIpcClient = new ipc::CoreIpcClient(this);` na:

```cpp
          m_coreIpcClient = new ipc::CoreIpcClient(this, m_ipcName);
```

- w `checkExistingProcess()` (linia ~150) zamień `auto *client = new ipc::CoreIpcClient(this);` na:

```cpp
  auto *client = new ipc::CoreIpcClient(this, m_ipcName);
```

Bez tego GUI sprawdzające "istniejący proces" klienta połączyłoby się z serwerem (domyślna nazwa) i przy niezgodnej wersji kazałoby mu się zatrzymać.

Sprawdź, że nie zostało żadne inne tworzenie klienta IPC z domyślną nazwą:

```powershell
rg -n "new ipc::CoreIpcClient\(this\)" src/lib/gui
```

Expected: zero wyników.

- [ ] **Step 7: Build i testy**

```powershell
cmake --build build
ctest --test-dir build --output-on-failure
```

Expected: build OK, testy PASS.

- [ ] **Step 8: Commit**

```powershell
git add src/lib/common src/lib/gui src/unittests/gui
git commit -m "feat(gui): ustawienia trybu dwukierunkowego i plik ustawień klienta"
```

---

### Task 7: GUI - opcja w ustawieniach i drugi proces

**Files:**
- Modify: `src/lib/gui/dialogs/SettingsDialog.ui` (nowa grupa w zakładce z `cbPreventSleep`, linia ~89)
- Modify: `src/lib/gui/dialogs/SettingsDialog.cpp` (linie ~129, ~231, ~264, ~384, ~431, ~466, ~495 - wzorzec `cbPreventSleep`)
- Modify: `src/lib/gui/MainWindow.h:174`, `src/lib/gui/MainWindow.cpp` (konstruktor ~249-281, `handlePeerFingerprint` ~857, `trustedFingerprintDatabase` ~1221, `coreProcessStateChanged` ~960)

**Interfaces:**
- Consumes: `Settings::Dual::*`, `dualClientSettingsFile()`, `writeDualClientSettings()`, `CoreProcess::setIpcName/setExtraArgs` (Task 6); opcje `--dual`, `--new-instance`, `--settings`, `--ipc-name` (Task 3, 5).
- Produces: działający tryb dwukierunkowy z GUI.

- [ ] **Step 1: Kontrolki w SettingsDialog.ui**

W Qt Designer (`C:\Qt\6.8.3\msvc2022_64\bin\designer.exe`) albo ręcznie w XML dodaj w tej samej zakładce co `cbPreventSleep` grupę `QGroupBox` `groupDual` z tytułem `Tryb dwukierunkowy`, a w niej:
- `QCheckBox` `cbDualEnabled`, tekst `Steruj też tym komputerem z drugiego (połącz jako klient)`,
- `QLineEdit` `lineDualRemoteHost`, placeholder `adres lub nazwa drugiego komputera`.

- [ ] **Step 2: Logika SettingsDialog**

Według wzorca `cbPreventSleep`:

```cpp
// konstruktor, przy innych connect (~129)
connect(ui->cbDualEnabled, &QCheckBox::toggled, this, &SettingsDialog::setButtonBoxEnabledButtons);
connect(ui->cbDualEnabled, &QCheckBox::toggled, ui->lineDualRemoteHost, &QLineEdit::setEnabled);
connect(ui->lineDualRemoteHost, &QLineEdit::textChanged, this, &SettingsDialog::setButtonBoxEnabledButtons);

// zapis (~231)
Settings::setValue(Settings::Dual::Enabled, ui->cbDualEnabled->isChecked());
Settings::setValue(Settings::Dual::RemoteHost, ui->lineDualRemoteHost->text().trimmed());

// odczyt (~264)
ui->cbDualEnabled->setChecked(Settings::value(Settings::Dual::Enabled).toBool());
ui->lineDualRemoteHost->setText(Settings::value(Settings::Dual::RemoteHost).toString());
ui->lineDualRemoteHost->setEnabled(ui->cbDualEnabled->isChecked());

// zapisywalność (~384)
ui->cbDualEnabled->setEnabled(writable);

// "czy zmieniono" (~431), dopisz do warunku ||:
(ui->cbDualEnabled->isChecked() != Settings::value(Settings::Dual::Enabled).toBool()) ||
(ui->lineDualRemoteHost->text().trimmed() != Settings::value(Settings::Dual::RemoteHost).toString()) ||

// "czy domyślne" (~466), dopisz do warunku &&:
(ui->cbDualEnabled->isChecked() == Settings::defaultValue(Settings::Dual::Enabled).toBool()) &&

// reset (~495)
ui->cbDualEnabled->setChecked(Settings::defaultValue(Settings::Dual::Enabled).toBool());
ui->lineDualRemoteHost->clear();
```

- [ ] **Step 3: Drugi CoreProcess w MainWindow**

`MainWindow.h` pod `m_coreProcess` (linia ~174):

```cpp
  deskflow::gui::CoreProcess m_dualClientProcess;
```

oraz prywatne metody:

```cpp
  bool isDualEnabled() const;
  void applyDualArgs();
  void startDualClient();
  void stopDualClient();
```

i zmień deklarację `handlePeerFingerprint` oraz `trustedFingerprintDatabase`:

```cpp
  void handlePeerFingerprint(const QString &fingerprint, deskflow::gui::CoreProcess &process);
  QString trustedFingerprintDatabase(const deskflow::gui::CoreProcess &process) const;
```

`MainWindow.cpp` - lista inicjalizacyjna konstruktora: `m_dualClientProcess` ma ten sam konstruktor co `m_coreProcess` (`CoreProcess(const ServerConfig &)`); dopisz go zaraz za `m_coreProcess(...)` z tym samym argumentem.

W konstruktorze, po istniejących `connect(&m_coreProcess, ...)`:

```cpp
  m_dualClientProcess.setMode(CoreMode::Client);
  m_dualClientProcess.setIpcName(QStringLiteral("%1-client").arg(kCoreIpcName));
  connect(&m_dualClientProcess, &CoreProcess::peerFingerprint, this, [this](const QString &fingerprint) {
    handlePeerFingerprint(fingerprint, m_dualClientProcess);
  });
  connect(&m_dualClientProcess, &CoreProcess::connectionStateChanged, this, [this](ConnectionState state) {
    const auto text = state == ConnectionState::Connected ? tr("Dual mode: connected to %1") : tr("Dual mode: not connected to %1");
    m_statusBar->showMessage(text.arg(Settings::value(Settings::Dual::RemoteHost).toString()));
  });
```

i zmień istniejące połączenie fingerprintu (linia ~281):

```cpp
  connect(&m_coreProcess, &CoreProcess::peerFingerprint, this, [this](const QString &fingerprint) {
    handlePeerFingerprint(fingerprint, m_coreProcess);
  });
```

Nowe metody:

```cpp
bool MainWindow::isDualEnabled() const
{
  return m_coreProcess.mode() == CoreMode::Server && Settings::value(Settings::Dual::Enabled).toBool() &&
         !Settings::value(Settings::Dual::RemoteHost).toString().isEmpty();
}

void MainWindow::startDualClient()
{
  if (!isDualEnabled() || m_dualClientProcess.isStarted())
    return;

  const auto target = deskflow::gui::dualClientSettingsFile();
  const auto remoteHost = Settings::value(Settings::Dual::RemoteHost).toString();
  if (!deskflow::gui::writeDualClientSettings(Settings::settingsFile(), target, remoteHost)) {
    qCritical("dual mode: unable to prepare client settings");
    return;
  }

  m_dualClientProcess.setExtraArgs(
      {QStringLiteral("--dual"), QStringLiteral("--new-instance"), QStringLiteral("--settings"), target,
       QStringLiteral("--ipc-name"), QStringLiteral("%1-client").arg(kCoreIpcName)}
  );
  m_dualClientProcess.start(Settings::ProcessMode::Desktop);
}

void MainWindow::stopDualClient()
{
  if (m_dualClientProcess.processState() != ProcessState::Stopped)
    m_dualClientProcess.stop(Settings::ProcessMode::Desktop);
}
```

Główny proces serwera też potrzebuje `--dual`. Argumenty ustawiamy w jednej metodzie i wywołujemy ją wszędzie, gdzie może się zmienić tryb albo ustawienia (wywołań `start`/`restart` nie ruszamy). Dodaj prywatną metodę (deklaracja w `MainWindow.h` obok `isDualEnabled`):

```cpp
void MainWindow::applyDualArgs()
{
  m_coreProcess.setExtraArgs(isDualEnabled() ? QStringList{QStringLiteral("--dual")} : QStringList{});
}
```

Wywołaj `applyDualArgs();` w trzech miejscach:
1. w konstruktorze, po `connect`-ach dla `m_dualClientProcess`,
2. zaraz po `m_coreProcess.setMode(mode);` (linia ~526),
3. w `MainWindow::openSettings()` (linia ~478), zaraz po `applyConfig();` - przed istniejącym `m_coreProcess.restart();`. Dodaj tam też zatrzymanie klienta, gdy tryb został wyłączony:

```cpp
    applyConfig();
    applyDualArgs();
    if (!isDualEnabled()) {
      stopDualClient();
    }
```

Restart serwera przejdzie przez `Stopped` -> `Started`, więc `coreProcessStateChanged` sam zatrzyma i uruchomi klienta z nowymi ustawieniami.

W `coreProcessStateChanged` (linia ~960), na początku funkcji po `updateStatus();`:

```cpp
  if (state == Started) {
    startDualClient();
  } else if (state == Stopped) {
    stopDualClient();
  }
```

Na rozruch kolejności: serwer startuje pierwszy, `DualRoleLinkClient` i tak ponawia co 2 s, więc kolejność nie jest krytyczna.

- [ ] **Step 4: Fingerprint dla obu procesów**

`handlePeerFingerprint(const QString &fingerprint, CoreProcess &process)`: zamień w treści każde `m_coreProcess` na `process` (linie ~863, ~878, ~890, ~895) i wywołanie `trustedFingerprintDatabase()` na `trustedFingerprintDatabase(process)`.

`trustedFingerprintDatabase(const CoreProcess &process)`:

```cpp
QString MainWindow::trustedFingerprintDatabase(const CoreProcess &process) const
{
  const bool isClient = process.mode() == CoreMode::Client;
  return isClient ? Settings::tlsTrustedServersDb() : Settings::tlsTrustedClientsDb();
}
```

Znajdź pozostałe wywołania bez argumentu i podaj `m_coreProcess`:

```powershell
rg -n "trustedFingerprintDatabase\(\)" src/lib/gui
```

Expected po poprawkach: zero wyników.

- [ ] **Step 5: Include**

W `MainWindow.cpp`:

```cpp
#include "gui/core/DualClientSettings.h"
```

- [ ] **Step 6: Build, testy, start GUI**

```powershell
cmake --build build
ctest --test-dir build --output-on-failure
.\build\bin\deskflow.exe
```

Expected: build OK, testy PASS. W GUI: Ustawienia -> sekcja "Tryb dwukierunkowy" widoczna; zaznacz, wpisz `127.0.0.1`, zapisz, uruchom serwer. W logu GUI dwa procesy core (`server ... --dual` i `client --dual --new-instance ...`), na pasku stanu `Dual mode: ...`.

- [ ] **Step 7: Commit**

```powershell
git add src/lib/gui
git commit -m "feat(gui): tryb dwukierunkowy - drugi proces klienta z GUI"
```

---

### Task 8: Test na dwóch komputerach

**Files:** brak zmian w kodzie, chyba że testy wykażą błąd (wtedy poprawka + test + osobny commit).

- [ ] **Step 1: Paczka na drugi komputer**

```powershell
cmake -S . -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DBUILD_INSTALLER=OFF -DBUILD_TESTS=OFF
cmake --build build-rel
windeployqt .\build-rel\bin\deskflow.exe
Compress-Archive -Path .\build-rel\bin\* -DestinationPath .\deskflow-dual.zip -Force
```

Skopiuj `deskflow-dual.zip` na drugi komputer, rozpakuj, odinstaluj tam oficjalny Deskflow (albo go zatrzymaj), uruchom `deskflow.exe` z rozpakowanego folderu.

- [ ] **Step 2: Konfiguracja**

Na A i B: tryb serwera, w układzie ekranów drugi komputer jako sąsiad (A: B po prawej; B: A po lewej). Ustawienia -> Tryb dwukierunkowy: włącz, adres drugiego komputera. Start. Zaakceptuj odciski TLS po obu stronach.

- [ ] **Step 3: Scenariusze**

| # | Scenariusz | Oczekiwane |
|---|---|---|
| 1 | Mysz A: A -> B -> A; mysz B: B -> A -> B | brak odbijania kursora |
| 2 | Kursor A jest na B; chwytam mysz B i jadę na A | płynne przejście, w logu A `dual role link: local client entered` |
| 3 | Pisanie z klawiatury A na B i z B na A: Shift, Ctrl+C/V, Alt+Tab, `ąęółżźćń` | znaki poprawne |
| 4 | 20 szybkich przejść tam i z powrotem | brak wiszących Shift/Ctrl |
| 5 | Restart B | A działa dalej lokalnie, po starcie B tryb wraca sam |
| 6 | Tryb dwukierunkowy wyłączony na obu | zachowanie jak oficjalny Deskflow |

Wyniki wpisz do `docs/superpowers/plans/2026-12-10-wyniki-testow.md` (scenariusz, OK/błąd, uwagi).

- [ ] **Step 4: Commit wyników**

```powershell
git add docs/superpowers/plans/2026-12-10-wyniki-testow.md
git commit -m "docs: wyniki testów trybu dwukierunkowego"
```
