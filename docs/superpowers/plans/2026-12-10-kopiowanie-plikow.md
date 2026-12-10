# Kopiowanie plików przez schowek - plan implementacji

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ctrl+C na plikach/folderach na jednym komputerze i Ctrl+V w Eksploratorze na drugim (do 100 MB), w obu kierunkach serwer <-> klient.

**Architecture:** Nowy format schowka `Files` (lokalnie: lista ścieżek z `CF_HDROP`; na łączu: tekstowy manifest). Strona, która dostała manifest, wysyła `DFRQ <id>`; właściciel strumieniuje pliki komunikatami `DFCH` po 64 KB, każdy kolejny po `StreamOutputFlushed`. Odbiorca zapisuje do `%TEMP%\Deskflow\incoming\<id>\` i ustawia lokalny schowek na te pliki. Logika w `src/lib/deskflow/filetransfer/` (bez Windows), konwerter `CF_HDROP` w `src/lib/platform`.

**Tech Stack:** C++20 (`std::filesystem`), Qt 6.8 (Test, IPC do GUI), Win32 (`CF_HDROP`, `DragQueryFileW`), CMake/Ninja, MSVC.

**Spec:** `docs/superpowers/specs/2026-12-10-kopiowanie-plikow-design.md`

## Global Constraints

- Limity: `kMaxFileTransferBytes = 104857600` (100 MB), `kMaxFileTransferEntries = 10000`, `kFileChunkBytes = 65536`, timeout odbioru `15.0` s, sprzątanie `incoming` starszych niż 24 h, rejestr trzyma 4 ostatnie oferty.
- Komunikaty: `kMsgDFileRequest = "DFRQ%s"`, `kMsgDFileChunk = "DFCH%1i%s"`; typy kawałka: `1` FileStart (`"<rozmiar> <ścieżka>"`), `2` Data, `3` End, `4` Error (tekst).
- Manifest: nagłówek `DFMANIFEST 1`, potem `id <32 hex>`, `total <n>`, `toolarge <0|1>`, wpisy `d <ścieżka>` / `f <rozmiar> <ścieżka>`; separator ścieżek `/`, folder przed zawartością.
- Folder odbioru: `std::filesystem::temp_directory_path() / "Deskflow" / "incoming" / <id>`.
- Wersja protokołu bez zmian (1.8). Nowe komunikaty wysyła tylko strona, która dostała manifest.
- Teksty powiadomień w GUI po angielsku przez `tr()` (GUI Deskflow nie ma tłumaczenia polskiego); to odstępstwo od przykładowych polskich tekstów w specu, treść ta sama.
- Kod wieloplatformowy poza konwerterem `CF_HDROP` (`#ifdef`/`if(WIN32)` tam, gdzie trzeba).
- Nagłówki SPDX jak w repo; commity na gałęzi `file-copy` z końcówką `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Build: `dev.ps1` (VS Dev Shell + Qt w PATH); konfiguracja z `-DSKIP_BUILD_TESTS=ON`; testy: `ctest --test-dir build/src/unittests`. Znany błąd bazowy: `ArchNetworkTests`.
- Testy jednostkowe nie dotykają prawdziwego schowka systemowego użytkownika (konwerter testowany bez `SetClipboardData`).

---

## Mapa plików

| Plik | Zmiana | Odpowiedzialność |
|---|---|---|
| `src/lib/deskflow/IClipboard.h` | zmiana | `Format::Files` |
| `src/lib/deskflow/filetransfer/FileTransferTypes.h` | nowy | stałe, `ChunkType`, konwersje ścieżek UTF-8 |
| `src/lib/deskflow/filetransfer/FileManifest.h/.cpp` | nowy | manifest + `isSafeRelativePath` |
| `src/lib/deskflow/filetransfer/FileOfferRegistry.h/.cpp` | nowy | oferty nadawcy |
| `src/lib/deskflow/filetransfer/FileReceiver.h/.cpp` | nowy | zapis, walidacja, sprzątanie |
| `src/lib/deskflow/filetransfer/FileSender.h/.cpp` | nowy | strumieniowanie oferty |
| `src/lib/deskflow/filetransfer/FileClipboardBridge.h/.cpp` | nowy | schowek <-> łącze |
| `src/lib/deskflow/filetransfer/FileTransferEndpoint.h/.cpp` | nowy | jedno połączenie: żądania, kawałki, timeout, powiadomienia |
| `src/lib/deskflow/ProtocolTypes.h/.cpp` | zmiana | `DFRQ`, `DFCH` |
| `src/lib/platform/MSWindowsClipboardFilesConverter.h/.cpp` | nowy | `CF_HDROP` <-> ścieżki |
| `src/lib/platform/MSWindowsClipboard.cpp` | zmiana | rejestracja konwertera |
| `cmake/Libraries.cmake` | zmiana | `Shell32` |
| `src/lib/client/ServerProxy.h/.cpp`, `ServerProxy1_8.cpp` | zmiana | endpoint po stronie klienta |
| `src/lib/client/Client.cpp/.h` | zmiana | most przy wysyłaniu/odbiorze |
| `src/lib/server/ClientProxy1_8.h/.cpp` | zmiana | endpoint po stronie serwera |
| `src/lib/server/Server.h/.cpp` | zmiana | most, `sendClipboardTo` |
| `src/lib/gui/core/CoreProcess.h/.cpp`, `src/lib/gui/MainWindow.h/.cpp` | zmiana | powiadomienia |
| `src/unittests/deskflow/FileTransfer*Tests.*` | nowe | testy |
| `src/unittests/platform/MSWindowsClipboardFilesConverterTests.*` | nowy | test konwertera |

---

### Task 1: Format `Files`, typy i manifest

**Files:**
- Modify: `src/lib/deskflow/IClipboard.h:49-55`
- Create: `src/lib/deskflow/filetransfer/FileTransferTypes.h`, `FileManifest.h`, `FileManifest.cpp`
- Modify: `src/lib/deskflow/CMakeLists.txt` (lista źródeł obok `IClipboard.h`, linia ~51)
- Test: `src/unittests/deskflow/FileManifestTests.h/.cpp`, `src/unittests/deskflow/CMakeLists.txt`

**Interfaces:**
- Produces (namespace `deskflow::filetransfer`): stałe z Global Constraints; `enum class ChunkType : uint8_t { FileStart = 1, Data = 2, End = 3, Error = 4 }`; `std::filesystem::path pathFromUtf8(const std::string &)`; `std::string pathToUtf8(const std::filesystem::path &)`; `std::filesystem::path incomingRoot()`; `struct FileEntry { std::string relPath; uint64_t size; bool isDir; }`; `struct FileManifest { std::string id; uint64_t totalSize; bool tooLarge; std::vector<FileEntry> entries; }`; `std::string serializeManifest(const FileManifest &)`; `std::optional<FileManifest> parseManifest(std::string_view)`; `bool isSafeRelativePath(std::string_view)`.

- [ ] **Step 1: Test**

`src/unittests/deskflow/FileManifestTests.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class FileManifestTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void roundTrip();
  void tooLargeRoundTrip();
  void rejectsBadHeader();
  void rejectsBadId();
  void rejectsTotalMismatch();
  void rejectsUnsafePath();
  void safePathRules();

private:
  Log m_log;
};
```

`src/unittests/deskflow/FileManifestTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileManifestTests.h"

#include "deskflow/filetransfer/FileManifest.h"

using namespace deskflow::filetransfer;

namespace {
const std::string kId = "0123456789abcdef0123456789abcdef";

FileManifest sample()
{
  FileManifest m;
  m.id = kId;
  m.totalSize = 15;
  m.entries = {{"docs", 0, true}, {"docs/a.txt", 5, false}, {"docs/sub", 0, true}, {"docs/sub/b c.bin", 10, false}};
  return m;
}
} // namespace

void FileManifestTests::roundTrip()
{
  const auto text = serializeManifest(sample());
  QVERIFY(text.starts_with("DFMANIFEST 1\n"));
  const auto parsed = parseManifest(text);
  QVERIFY(parsed.has_value());
  QCOMPARE(parsed->id, kId);
  QCOMPARE(parsed->totalSize, uint64_t(15));
  QVERIFY(!parsed->tooLarge);
  QCOMPARE(parsed->entries.size(), size_t(4));
  QCOMPARE(parsed->entries[3].relPath, std::string("docs/sub/b c.bin"));
  QCOMPARE(parsed->entries[3].size, uint64_t(10));
  QVERIFY(parsed->entries[2].isDir);
}

void FileManifestTests::tooLargeRoundTrip()
{
  FileManifest m;
  m.id = kId;
  m.totalSize = 200 * 1024 * 1024ull;
  m.tooLarge = true;
  const auto parsed = parseManifest(serializeManifest(m));
  QVERIFY(parsed.has_value());
  QVERIFY(parsed->tooLarge);
  QVERIFY(parsed->entries.empty());
}

void FileManifestTests::rejectsBadHeader()
{
  QVERIFY(!parseManifest("DFMANIFEST 2\nid " + kId + "\ntotal 0\ntoolarge 0\n").has_value());
  QVERIFY(!parseManifest("").has_value());
}

void FileManifestTests::rejectsBadId()
{
  QVERIFY(!parseManifest("DFMANIFEST 1\nid xyz\ntotal 0\ntoolarge 0\n").has_value());
}

void FileManifestTests::rejectsTotalMismatch()
{
  QVERIFY(!parseManifest("DFMANIFEST 1\nid " + kId + "\ntotal 9\ntoolarge 0\nf 5 a.txt\n").has_value());
}

void FileManifestTests::rejectsUnsafePath()
{
  QVERIFY(!parseManifest("DFMANIFEST 1\nid " + kId + "\ntotal 1\ntoolarge 0\nf 1 ../evil.txt\n").has_value());
}

void FileManifestTests::safePathRules()
{
  QVERIFY(isSafeRelativePath("a.txt"));
  QVERIFY(isSafeRelativePath("dir/sub/a b.txt"));
  QVERIFY(!isSafeRelativePath(""));
  QVERIFY(!isSafeRelativePath("/abs"));
  QVERIFY(!isSafeRelativePath("C:/x"));
  QVERIFY(!isSafeRelativePath("a\\b"));
  QVERIFY(!isSafeRelativePath("a/../b"));
  QVERIFY(!isSafeRelativePath("a//b"));
  QVERIFY(!isSafeRelativePath("./a"));
  QVERIFY(!isSafeRelativePath("a/"));
}

QTEST_MAIN(FileManifestTests)
```

Dopisz do `src/unittests/deskflow/CMakeLists.txt`:

```cmake
create_test(
  NAME FileManifestTests
  DEPENDS app
  LIBS arch base io ${extra_libs}
  SOURCE FileManifestTests.cpp
  WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/deskflow"
)
```

- [ ] **Step 2: Test ma nie przejść**

`dev.ps1 -Cmd 'cmake -S . -B build; cmake --build build --target FileManifestTests'` - Expected: brak `deskflow/filetransfer/FileManifest.h`.

- [ ] **Step 3: Format Files**

`src/lib/deskflow/IClipboard.h`, w `enum class Format` przed `TotalFormats`:

```cpp
    Files,       //!< Files: local list of paths (one per line, UTF-8); on the wire a file manifest
```

(`Clipboard.h` i `EiClipboard.h` mają inicjalizatory 3-elementowe dla tablic `TotalFormats` - reszta jest zerowana, zmiana nie jest potrzebna.)

- [ ] **Step 4: FileTransferTypes.h**

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace deskflow::filetransfer {

inline constexpr uint64_t kMaxFileTransferBytes = 100ull * 1024 * 1024;
inline constexpr size_t kMaxFileTransferEntries = 10000;
inline constexpr size_t kFileChunkBytes = 64 * 1024;
inline constexpr double kReceiveTimeoutSeconds = 15.0;
inline constexpr size_t kMaxKeptOffers = 4;

enum class ChunkType : uint8_t
{
  FileStart = 1,
  Data = 2,
  End = 3,
  Error = 4
};

inline std::filesystem::path pathFromUtf8(const std::string &utf8)
{
  return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
}

inline std::string pathToUtf8(const std::filesystem::path &path)
{
  const auto u8 = path.u8string();
  return std::string(u8.begin(), u8.end());
}

//! UTF-8 path with '/' separators
inline std::string genericUtf8(const std::filesystem::path &path)
{
  const auto u8 = path.generic_u8string();
  return std::string(u8.begin(), u8.end());
}

inline std::filesystem::path incomingRoot()
{
  return std::filesystem::temp_directory_path() / "Deskflow" / "incoming";
}

} // namespace deskflow::filetransfer
```

- [ ] **Step 5: FileManifest**

`FileManifest.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace deskflow::filetransfer {

struct FileEntry
{
  std::string relPath; //!< '/' separated, safe relative path
  uint64_t size = 0;
  bool isDir = false;
  bool operator==(const FileEntry &) const = default;
};

struct FileManifest
{
  std::string id; //!< 32 lowercase hex chars
  uint64_t totalSize = 0;
  bool tooLarge = false;
  std::vector<FileEntry> entries;
};

std::string serializeManifest(const FileManifest &manifest);
std::optional<FileManifest> parseManifest(std::string_view text);

//! Relative path that cannot escape the receive folder: no '..', '.', empty parts, '\\', ':' or leading '/'
bool isSafeRelativePath(std::string_view path);

} // namespace deskflow::filetransfer
```

`FileManifest.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileManifest.h"

#include "deskflow/filetransfer/FileTransferTypes.h"

#include <charconv>

namespace deskflow::filetransfer {

namespace {

std::optional<uint64_t> toNumber(std::string_view text)
{
  uint64_t value = 0;
  const auto *end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(text.data(), end, value);
  if (ec != std::errc() || ptr != end || text.empty())
    return std::nullopt;
  return value;
}

bool isHexId(std::string_view id)
{
  if (id.size() != 32)
    return false;
  for (char c : id) {
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
      return false;
  }
  return true;
}

std::vector<std::string_view> splitLines(std::string_view text)
{
  std::vector<std::string_view> lines;
  size_t start = 0;
  while (start < text.size()) {
    const auto end = text.find('\n', start);
    if (end == std::string_view::npos) {
      lines.push_back(text.substr(start));
      break;
    }
    lines.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return lines;
}

std::optional<std::string_view> valueAfter(std::string_view line, std::string_view key)
{
  if (!line.starts_with(key) || line.size() <= key.size() || line[key.size()] != ' ')
    return std::nullopt;
  return line.substr(key.size() + 1);
}

} // namespace

bool isSafeRelativePath(std::string_view path)
{
  if (path.empty() || path.front() == '/' || path.back() == '/')
    return false;
  if (path.find('\\') != std::string_view::npos || path.find(':') != std::string_view::npos)
    return false;
  size_t start = 0;
  while (start <= path.size()) {
    const auto end = path.find('/', start);
    const auto part = path.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
    if (part.empty() || part == "." || part == "..")
      return false;
    if (end == std::string_view::npos)
      break;
    start = end + 1;
  }
  return true;
}

std::string serializeManifest(const FileManifest &manifest)
{
  std::string out = "DFMANIFEST 1\n";
  out += "id " + manifest.id + "\n";
  out += "total " + std::to_string(manifest.totalSize) + "\n";
  out += std::string("toolarge ") + (manifest.tooLarge ? "1" : "0") + "\n";
  for (const auto &entry : manifest.entries) {
    if (entry.isDir)
      out += "d " + entry.relPath + "\n";
    else
      out += "f " + std::to_string(entry.size) + " " + entry.relPath + "\n";
  }
  return out;
}

std::optional<FileManifest> parseManifest(std::string_view text)
{
  const auto lines = splitLines(text);
  if (lines.size() < 4 || lines[0] != "DFMANIFEST 1")
    return std::nullopt;

  FileManifest m;
  const auto id = valueAfter(lines[1], "id");
  const auto total = valueAfter(lines[2], "total");
  const auto tooLarge = valueAfter(lines[3], "toolarge");
  if (!id || !isHexId(*id) || !total || !tooLarge || (*tooLarge != "0" && *tooLarge != "1"))
    return std::nullopt;
  const auto totalValue = toNumber(*total);
  if (!totalValue)
    return std::nullopt;
  m.id = std::string(*id);
  m.totalSize = *totalValue;
  m.tooLarge = *tooLarge == "1";

  uint64_t sum = 0;
  for (size_t i = 4; i < lines.size(); ++i) {
    const auto line = lines[i];
    if (const auto dir = valueAfter(line, "d")) {
      if (!isSafeRelativePath(*dir))
        return std::nullopt;
      m.entries.push_back({std::string(*dir), 0, true});
    } else if (const auto file = valueAfter(line, "f")) {
      const auto space = file->find(' ');
      if (space == std::string_view::npos)
        return std::nullopt;
      const auto size = toNumber(file->substr(0, space));
      const auto rel = file->substr(space + 1);
      if (!size || !isSafeRelativePath(rel))
        return std::nullopt;
      sum += *size;
      m.entries.push_back({std::string(rel), *size, false});
    } else {
      return std::nullopt;
    }
  }

  if (!m.tooLarge && sum != m.totalSize)
    return std::nullopt;
  if (m.entries.size() > kMaxFileTransferEntries)
    return std::nullopt;
  return m;
}

} // namespace deskflow::filetransfer
```

W `src/lib/deskflow/CMakeLists.txt`, obok `IClipboard.h`, dopisz:

```cmake
  filetransfer/FileManifest.cpp
  filetransfer/FileManifest.h
  filetransfer/FileTransferTypes.h
```

- [ ] **Step 6: Testy**

`dev.ps1 -Cmd 'cmake --build build; ctest --test-dir build/src/unittests'` - Expected: `FileManifestTests` PASS, poza `ArchNetworkTests` wszystko PASS (także `ClipboardTests` po dodaniu formatu).

- [ ] **Step 7: Commit**

```bash
git add src/lib/deskflow src/unittests/deskflow
git commit -m "feat(files): format Files w schowku i manifest plików"
```

---

### Task 2: Rejestr ofert

**Files:**
- Create: `src/lib/deskflow/filetransfer/FileOfferRegistry.h/.cpp`
- Modify: `src/lib/deskflow/CMakeLists.txt`
- Test: `src/unittests/deskflow/FileOfferRegistryTests.h/.cpp`, `CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1.
- Produces: `struct Offer { FileManifest manifest; std::vector<std::filesystem::path> sources; std::vector<std::string> localPaths; }` (`sources[i]` odpowiada `manifest.entries[i]`, pusta ścieżka dla folderów); `class FileOfferRegistry { explicit FileOfferRegistry(std::function<std::string()> idGenerator = {}); const FileManifest &createOffer(const std::vector<std::string> &localPaths); const Offer *find(const std::string &id) const; static FileOfferRegistry &instance(); }`; `std::string randomOfferId()`.

- [ ] **Step 1: Test**

`FileOfferRegistryTests.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/Log.h"

#include <QTest>

class FileOfferRegistryTests : public QObject
{
  Q_OBJECT
private Q_SLOTS:
  void walksFoldersRecursively();
  void reusesIdForSameSelection();
  void newIdWhenFilesChange();
  void tooLargeBySize();
  void tooLargeByCount();
  void skipsMissingPaths();
  void keepsOnlyLatestOffers();

private:
  Log m_log;
};
```

`FileOfferRegistryTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileOfferRegistryTests.h"

#include "deskflow/filetransfer/FileOfferRegistry.h"

#include <QTemporaryDir>

#include <fstream>

using namespace deskflow::filetransfer;
namespace fs = std::filesystem;

namespace {
void writeFile(const fs::path &path, size_t size)
{
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << std::string(size, 'x');
}

std::function<std::string()> counterIds()
{
  auto counter = std::make_shared<int>(0);
  return [counter] {
    auto s = std::to_string(++*counter);
    return std::string(32 - s.size(), '0') + s;
  };
}
} // namespace

void FileOfferRegistryTests::walksFoldersRecursively()
{
  QTemporaryDir tmp;
  const fs::path root = tmp.path().toStdWString();
  writeFile(root / "docs" / "a.txt", 5);
  writeFile(root / "docs" / "sub" / "b.txt", 7);
  writeFile(root / "single.bin", 3);

  FileOfferRegistry registry(counterIds());
  const auto &m = registry.createOffer({pathToUtf8(root / "docs"), pathToUtf8(root / "single.bin")});

  QVERIFY(!m.tooLarge);
  QCOMPARE(m.totalSize, uint64_t(15));
  std::vector<std::string> rels;
  for (const auto &e : m.entries)
    rels.push_back((e.isDir ? "d:" : "f:") + e.relPath);
  std::sort(rels.begin(), rels.end());
  const std::vector<std::string> expected = {"d:docs", "d:docs/sub", "f:docs/a.txt", "f:docs/sub/b.txt", "f:single.bin"};
  QCOMPARE(rels, expected);

  const auto *offer = registry.find(m.id);
  QVERIFY(offer != nullptr);
  QCOMPARE(offer->sources.size(), m.entries.size());
}

void FileOfferRegistryTests::reusesIdForSameSelection()
{
  QTemporaryDir tmp;
  const fs::path file = fs::path(tmp.path().toStdWString()) / "a.txt";
  writeFile(file, 4);
  FileOfferRegistry registry(counterIds());
  const auto first = registry.createOffer({pathToUtf8(file)}).id;
  const auto second = registry.createOffer({pathToUtf8(file)}).id;
  QCOMPARE(first, second);
}

void FileOfferRegistryTests::newIdWhenFilesChange()
{
  QTemporaryDir tmp;
  const fs::path file = fs::path(tmp.path().toStdWString()) / "a.txt";
  writeFile(file, 4);
  FileOfferRegistry registry(counterIds());
  const auto first = registry.createOffer({pathToUtf8(file)}).id;
  writeFile(file, 9);
  const auto second = registry.createOffer({pathToUtf8(file)}).id;
  QVERIFY(first != second);
}

void FileOfferRegistryTests::tooLargeBySize()
{
  QTemporaryDir tmp;
  const fs::path file = fs::path(tmp.path().toStdWString()) / "big.bin";
  { std::ofstream out(file, std::ios::binary); }
  fs::resize_file(file, kMaxFileTransferBytes + 1); // sparse, nothing written
  FileOfferRegistry registry(counterIds());
  const auto &m = registry.createOffer({pathToUtf8(file)});
  QVERIFY(m.tooLarge);
  QVERIFY(m.entries.empty());
  QVERIFY(m.totalSize > kMaxFileTransferBytes);
}

void FileOfferRegistryTests::tooLargeByCount()
{
  QTemporaryDir tmp;
  const fs::path dir = fs::path(tmp.path().toStdWString()) / "many";
  fs::create_directories(dir);
  for (size_t i = 0; i <= kMaxFileTransferEntries; ++i)
    std::ofstream(dir / (std::to_string(i) + ".txt"));
  FileOfferRegistry registry(counterIds());
  QVERIFY(registry.createOffer({pathToUtf8(dir)}).tooLarge);
}

void FileOfferRegistryTests::skipsMissingPaths()
{
  QTemporaryDir tmp;
  const fs::path file = fs::path(tmp.path().toStdWString()) / "a.txt";
  writeFile(file, 2);
  FileOfferRegistry registry(counterIds());
  const auto &m = registry.createOffer({pathToUtf8(file), pathToUtf8(fs::path(tmp.path().toStdWString()) / "nope")});
  QCOMPARE(m.entries.size(), size_t(1));
}

void FileOfferRegistryTests::keepsOnlyLatestOffers()
{
  QTemporaryDir tmp;
  FileOfferRegistry registry(counterIds());
  std::string firstId;
  for (int i = 0; i < 6; ++i) {
    const fs::path file = fs::path(tmp.path().toStdWString()) / (std::to_string(i) + ".txt");
    writeFile(file, 1);
    const auto id = registry.createOffer({pathToUtf8(file)}).id;
    if (i == 0)
      firstId = id;
  }
  QVERIFY(registry.find(firstId) == nullptr);
}

QTEST_MAIN(FileOfferRegistryTests)
```

Dopisz `create_test(NAME FileOfferRegistryTests ...)` w `src/unittests/deskflow/CMakeLists.txt` (jak w Task 1, `SOURCE FileOfferRegistryTests.cpp`).

- [ ] **Step 2: Test ma nie przejść** (brak nagłówka).

- [ ] **Step 3: Implementacja**

`FileOfferRegistry.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/filetransfer/FileManifest.h"
#include "deskflow/filetransfer/FileTransferTypes.h"

#include <deque>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace deskflow::filetransfer {

struct Offer
{
  FileManifest manifest;
  std::vector<std::filesystem::path> sources; //!< same index as manifest.entries; empty for folders
  std::vector<std::string> localPaths;        //!< selection the offer was made from
};

std::string randomOfferId();

class FileOfferRegistry
{
public:
  explicit FileOfferRegistry(std::function<std::string()> idGenerator = {});

  //! Builds an offer from the local selection; reuses the latest offer's id if nothing changed
  const FileManifest &createOffer(const std::vector<std::string> &localPaths);
  const Offer *find(const std::string &id) const;

  //! Process wide registry used by the client and the server
  static FileOfferRegistry &instance();

private:
  std::function<std::string()> m_idGenerator;
  std::deque<Offer> m_offers;
};

} // namespace deskflow::filetransfer
```

`FileOfferRegistry.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileOfferRegistry.h"

#include "base/Log.h"

#include <random>

namespace fs = std::filesystem;

namespace deskflow::filetransfer {

std::string randomOfferId()
{
  static const char *hex = "0123456789abcdef";
  std::random_device rd;
  std::string id;
  for (int i = 0; i < 32; ++i)
    id += hex[rd() % 16];
  return id;
}

FileOfferRegistry::FileOfferRegistry(std::function<std::string()> idGenerator)
    : m_idGenerator(idGenerator ? std::move(idGenerator) : randomOfferId)
{
}

FileOfferRegistry &FileOfferRegistry::instance()
{
  static FileOfferRegistry registry;
  return registry;
}

namespace {

//! Returns false when a limit was exceeded
bool addEntry(Offer &offer, FileEntry entry, const fs::path &source)
{
  offer.manifest.totalSize += entry.size;
  offer.manifest.entries.push_back(std::move(entry));
  offer.sources.push_back(source);
  return offer.manifest.totalSize <= kMaxFileTransferBytes &&
         offer.manifest.entries.size() <= kMaxFileTransferEntries;
}

bool walk(Offer &offer, const fs::path &top)
{
  std::error_code ec;
  const auto name = pathToUtf8(top.filename());
  if (fs::is_directory(top, ec)) {
    if (!addEntry(offer, {name, 0, true}, {}))
      return false;
    for (auto it = fs::recursive_directory_iterator(top, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      const auto rel = name + "/" + genericUtf8(fs::relative(it->path(), top));
      if (it->is_directory(ec)) {
        if (!addEntry(offer, {rel, 0, true}, {}))
          return false;
      } else if (it->is_regular_file(ec)) {
        if (!addEntry(offer, {rel, it->file_size(ec), false}, it->path()))
          return false;
      }
    }
    return true;
  }
  if (fs::is_regular_file(top, ec))
    return addEntry(offer, {name, fs::file_size(top, ec), false}, top);
  LOG_WARN("file transfer: skipping missing path: %s", pathToUtf8(top).c_str());
  return true;
}

} // namespace

const FileManifest &FileOfferRegistry::createOffer(const std::vector<std::string> &localPaths)
{
  Offer offer;
  offer.localPaths = localPaths;
  for (const auto &path : localPaths) {
    if (!walk(offer, pathFromUtf8(path))) {
      offer.manifest.tooLarge = true;
      offer.manifest.entries.clear();
      offer.sources.clear();
      break;
    }
  }

  if (!m_offers.empty()) {
    const auto &last = m_offers.back();
    if (last.localPaths == offer.localPaths && last.manifest.entries == offer.manifest.entries &&
        last.manifest.totalSize == offer.manifest.totalSize && last.manifest.tooLarge == offer.manifest.tooLarge) {
      return last.manifest;
    }
  }

  offer.manifest.id = m_idGenerator();
  m_offers.push_back(std::move(offer));
  while (m_offers.size() > kMaxKeptOffers)
    m_offers.pop_front();
  return m_offers.back().manifest;
}

const Offer *FileOfferRegistry::find(const std::string &id) const
{
  for (const auto &offer : m_offers) {
    if (offer.manifest.id == id)
      return &offer;
  }
  return nullptr;
}

} // namespace deskflow::filetransfer
```

CMake (`src/lib/deskflow/CMakeLists.txt`): `filetransfer/FileOfferRegistry.cpp`, `filetransfer/FileOfferRegistry.h`.

- [ ] **Step 4: Testy** - `FileOfferRegistryTests` PASS (test `tooLargeByCount` tworzy 10 001 pustych plików - kilka sekund).

- [ ] **Step 5: Commit** - `feat(files): rejestr ofert plików z limitami`.

---

### Task 3: Odbiorca

**Files:**
- Create: `src/lib/deskflow/filetransfer/FileReceiver.h/.cpp`
- Test: `src/unittests/deskflow/FileReceiverTests.h/.cpp`

**Interfaces:**
- Consumes: Task 1.
- Produces: `class FileReceiver { enum class State { Receiving, Completed, Failed }; FileReceiver(FileManifest manifest, std::filesystem::path folder); bool begin(); void onChunk(ChunkType type, std::string_view payload); void abort(const std::string &reason); State state() const; const std::string &error() const; std::vector<std::string> topLevelPaths() const; uint64_t receivedBytes() const; }`; `void cleanupOldIncoming(const std::filesystem::path &root, std::chrono::hours maxAge, const std::string &keepId)`.

- [ ] **Step 1: Test**

`FileReceiverTests.h` (sloty: `receivesFilesAndFolders`, `rejectsFileOutsideManifest`, `rejectsTooManyBytes`, `rejectsDataWithoutStart`, `errorChunkFails`, `abortDeletesFolder`, `endBeforeAllFilesFails`, `cleanupRemovesOldFolders`; pole `Log m_log;`).

`FileReceiverTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileReceiverTests.h"

#include "deskflow/filetransfer/FileReceiver.h"

#include <QTemporaryDir>

#include <fstream>
#include <sstream>

using namespace deskflow::filetransfer;
namespace fs = std::filesystem;

namespace {
FileManifest manifest()
{
  FileManifest m;
  m.id = std::string(32, 'a');
  m.totalSize = 8;
  m.entries = {{"dir", 0, true}, {"dir/a.txt", 3, false}, {"b.txt", 5, false}};
  return m;
}

std::string readAll(const fs::path &path)
{
  std::ifstream in(path, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}
} // namespace

void FileReceiverTests::receivesFilesAndFolders()
{
  QTemporaryDir tmp;
  const fs::path folder = fs::path(tmp.path().toStdWString()) / "t1";
  FileReceiver r(manifest(), folder);
  QVERIFY(r.begin());
  r.onChunk(ChunkType::FileStart, "3 dir/a.txt");
  r.onChunk(ChunkType::Data, "abc");
  r.onChunk(ChunkType::FileStart, "5 b.txt");
  r.onChunk(ChunkType::Data, "12");
  r.onChunk(ChunkType::Data, "345");
  r.onChunk(ChunkType::End, "");
  QCOMPARE(r.state(), FileReceiver::State::Completed);
  QCOMPARE(readAll(folder / "dir" / "a.txt"), std::string("abc"));
  QCOMPARE(readAll(folder / "b.txt"), std::string("12345"));
  auto top = r.topLevelPaths();
  std::sort(top.begin(), top.end());
  QCOMPARE(top.size(), size_t(2));
  QCOMPARE(top[0], pathToUtf8(folder / "b.txt"));
  QCOMPARE(top[1], pathToUtf8(folder / "dir"));
}

void FileReceiverTests::rejectsFileOutsideManifest()
{
  QTemporaryDir tmp;
  const fs::path folder = fs::path(tmp.path().toStdWString()) / "t2";
  FileReceiver r(manifest(), folder);
  QVERIFY(r.begin());
  r.onChunk(ChunkType::FileStart, "3 other.txt");
  QCOMPARE(r.state(), FileReceiver::State::Failed);
  QVERIFY(!fs::exists(folder));
}

void FileReceiverTests::rejectsTooManyBytes()
{
  QTemporaryDir tmp;
  FileReceiver r(manifest(), fs::path(tmp.path().toStdWString()) / "t3");
  QVERIFY(r.begin());
  r.onChunk(ChunkType::FileStart, "3 dir/a.txt");
  r.onChunk(ChunkType::Data, "abcd");
  QCOMPARE(r.state(), FileReceiver::State::Failed);
}

void FileReceiverTests::rejectsDataWithoutStart()
{
  QTemporaryDir tmp;
  FileReceiver r(manifest(), fs::path(tmp.path().toStdWString()) / "t4");
  QVERIFY(r.begin());
  r.onChunk(ChunkType::Data, "abc");
  QCOMPARE(r.state(), FileReceiver::State::Failed);
}

void FileReceiverTests::errorChunkFails()
{
  QTemporaryDir tmp;
  FileReceiver r(manifest(), fs::path(tmp.path().toStdWString()) / "t5");
  QVERIFY(r.begin());
  r.onChunk(ChunkType::Error, "cannot read b.txt");
  QCOMPARE(r.state(), FileReceiver::State::Failed);
  QCOMPARE(r.error(), std::string("cannot read b.txt"));
}

void FileReceiverTests::abortDeletesFolder()
{
  QTemporaryDir tmp;
  const fs::path folder = fs::path(tmp.path().toStdWString()) / "t6";
  FileReceiver r(manifest(), folder);
  QVERIFY(r.begin());
  r.onChunk(ChunkType::FileStart, "3 dir/a.txt");
  r.onChunk(ChunkType::Data, "ab");
  r.abort("disconnected");
  QCOMPARE(r.state(), FileReceiver::State::Failed);
  QVERIFY(!fs::exists(folder));
}

void FileReceiverTests::endBeforeAllFilesFails()
{
  QTemporaryDir tmp;
  FileReceiver r(manifest(), fs::path(tmp.path().toStdWString()) / "t7");
  QVERIFY(r.begin());
  r.onChunk(ChunkType::FileStart, "3 dir/a.txt");
  r.onChunk(ChunkType::Data, "abc");
  r.onChunk(ChunkType::End, "");
  QCOMPARE(r.state(), FileReceiver::State::Failed);
}

void FileReceiverTests::cleanupRemovesOldFolders()
{
  QTemporaryDir tmp;
  const fs::path root = tmp.path().toStdWString();
  fs::create_directories(root / "old");
  fs::create_directories(root / "new");
  fs::create_directories(root / "keep");
  const auto old = fs::file_time_type::clock::now() - std::chrono::hours(48);
  fs::last_write_time(root / "old", old);
  fs::last_write_time(root / "keep", old);
  cleanupOldIncoming(root, std::chrono::hours(24), "keep");
  QVERIFY(!fs::exists(root / "old"));
  QVERIFY(fs::exists(root / "new"));
  QVERIFY(fs::exists(root / "keep"));
}

QTEST_MAIN(FileReceiverTests)
```

Rejestracja `create_test(NAME FileReceiverTests ...)`.

- [ ] **Step 2: Test ma nie przejść.**

- [ ] **Step 3: Implementacja**

`FileReceiver.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/filetransfer/FileManifest.h"
#include "deskflow/filetransfer/FileTransferTypes.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace deskflow::filetransfer {

class FileReceiver
{
public:
  enum class State
  {
    Receiving,
    Completed,
    Failed
  };

  FileReceiver(FileManifest manifest, std::filesystem::path folder);
  ~FileReceiver();

  //! Creates the folder and all directories of the manifest
  bool begin();
  void onChunk(ChunkType type, std::string_view payload);
  //! Stops, deletes the folder; no-op after Completed
  void abort(const std::string &reason);

  State state() const
  {
    return m_state;
  }
  const std::string &error() const
  {
    return m_error;
  }
  const FileManifest &manifest() const
  {
    return m_manifest;
  }
  uint64_t receivedBytes() const
  {
    return m_received;
  }
  //! Absolute UTF-8 paths of the top level items, for the local clipboard
  std::vector<std::string> topLevelPaths() const;

private:
  void fail(const std::string &reason);
  void startFile(std::string_view payload);
  void writeData(std::string_view payload);
  void finish();

  FileManifest m_manifest;
  std::filesystem::path m_folder;
  std::map<std::string, uint64_t> m_expected; //!< files not yet started
  std::ofstream m_out;
  std::string m_current;
  uint64_t m_remaining = 0;
  uint64_t m_received = 0;
  State m_state = State::Receiving;
  std::string m_error;
};

//! Deletes subfolders of root older than maxAge, except keepId
void cleanupOldIncoming(const std::filesystem::path &root, std::chrono::hours maxAge, const std::string &keepId);

} // namespace deskflow::filetransfer
```

`FileReceiver.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileReceiver.h"

#include "base/Log.h"

#include <charconv>

namespace fs = std::filesystem;

namespace deskflow::filetransfer {

FileReceiver::FileReceiver(FileManifest manifest, fs::path folder)
    : m_manifest(std::move(manifest)),
      m_folder(std::move(folder))
{
  for (const auto &entry : m_manifest.entries) {
    if (!entry.isDir)
      m_expected[entry.relPath] = entry.size;
  }
}

FileReceiver::~FileReceiver()
{
  if (m_state == State::Receiving)
    abort("receiver destroyed");
}

bool FileReceiver::begin()
{
  std::error_code ec;
  fs::remove_all(m_folder, ec);
  fs::create_directories(m_folder, ec);
  for (const auto &entry : m_manifest.entries) {
    if (entry.isDir)
      fs::create_directories(m_folder / pathFromUtf8(entry.relPath), ec);
  }
  if (ec) {
    fail("cannot create folder: " + ec.message());
    return false;
  }
  return true;
}

void FileReceiver::onChunk(ChunkType type, std::string_view payload)
{
  if (m_state != State::Receiving)
    return;
  switch (type) {
  case ChunkType::FileStart:
    startFile(payload);
    break;
  case ChunkType::Data:
    writeData(payload);
    break;
  case ChunkType::End:
    finish();
    break;
  case ChunkType::Error:
    fail(std::string(payload));
    break;
  default:
    fail("unknown chunk type");
  }
}

void FileReceiver::startFile(std::string_view payload)
{
  if (m_remaining != 0) {
    fail("previous file incomplete: " + m_current);
    return;
  }
  m_out.close();
  const auto space = payload.find(' ');
  if (space == std::string_view::npos) {
    fail("bad file header");
    return;
  }
  uint64_t size = 0;
  const auto sizeText = payload.substr(0, space);
  const auto [ptr, ec] = std::from_chars(sizeText.data(), sizeText.data() + sizeText.size(), size);
  const std::string rel(payload.substr(space + 1));
  const auto it = m_expected.find(rel);
  if (ec != std::errc() || !isSafeRelativePath(rel) || it == m_expected.end() || it->second != size) {
    LOG_WARN("file transfer: rejected file header: %s", std::string(payload).c_str());
    fail("unexpected file: " + rel);
    return;
  }
  m_expected.erase(it);
  m_current = rel;
  m_remaining = size;
  m_out.open(m_folder / pathFromUtf8(rel), std::ios::binary | std::ios::trunc);
  if (!m_out) {
    fail("cannot write: " + rel);
  }
}

void FileReceiver::writeData(std::string_view payload)
{
  if (!m_out.is_open() || payload.size() > m_remaining) {
    fail("unexpected data");
    return;
  }
  m_out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
  if (!m_out) {
    fail("cannot write: " + m_current);
    return;
  }
  m_remaining -= payload.size();
  m_received += payload.size();
  if (m_remaining == 0)
    m_out.close();
}

void FileReceiver::finish()
{
  if (m_remaining != 0 || !m_expected.empty()) {
    fail("transfer ended early");
    return;
  }
  m_out.close();
  m_state = State::Completed;
}

void FileReceiver::abort(const std::string &reason)
{
  if (m_state == State::Receiving)
    fail(reason);
}

void FileReceiver::fail(const std::string &reason)
{
  m_state = State::Failed;
  m_error = reason;
  m_out.close();
  std::error_code ec;
  fs::remove_all(m_folder, ec);
  LOG_WARN("file transfer failed: %s", reason.c_str());
}

std::vector<std::string> FileReceiver::topLevelPaths() const
{
  std::set<std::string> tops;
  for (const auto &entry : m_manifest.entries)
    tops.insert(entry.relPath.substr(0, entry.relPath.find('/')));
  std::vector<std::string> out;
  for (const auto &top : tops)
    out.push_back(pathToUtf8(m_folder / pathFromUtf8(top)));
  return out;
}

void cleanupOldIncoming(const fs::path &root, std::chrono::hours maxAge, const std::string &keepId)
{
  std::error_code ec;
  if (!fs::is_directory(root, ec))
    return;
  const auto limit = fs::file_time_type::clock::now() - maxAge;
  for (const auto &entry : fs::directory_iterator(root, ec)) {
    if (!entry.is_directory(ec) || pathToUtf8(entry.path().filename()) == keepId)
      continue;
    if (entry.last_write_time(ec) < limit)
      fs::remove_all(entry.path(), ec);
  }
}

} // namespace deskflow::filetransfer
```

CMake: `filetransfer/FileReceiver.cpp/.h`.

- [ ] **Step 4: Testy** - PASS.
- [ ] **Step 5: Commit** - `feat(files): odbiorca plików z walidacją i sprzątaniem`.

---

### Task 4: Nadawca i pętla nadawca -> odbiorca

**Files:**
- Create: `src/lib/deskflow/filetransfer/FileSender.h/.cpp`
- Test: `src/unittests/deskflow/FileSenderTests.h/.cpp`

**Interfaces:**
- Consumes: Task 2 (`Offer`), Task 3 (`FileReceiver`).
- Produces: `class FileSender { using SendFn = std::function<void(ChunkType, const std::string &)>; FileSender(Offer offer, SendFn send); void sendNext(); bool done() const; }` - każde `sendNext()` wysyła dokładnie jeden komunikat.

- [ ] **Step 1: Test**

`FileSenderTests.h` (sloty: `loopbackReproducesFiles`, `oneMessagePerCall`, `missingFileSendsError`; `Log m_log;`).

`FileSenderTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileSenderTests.h"

#include "deskflow/filetransfer/FileOfferRegistry.h"
#include "deskflow/filetransfer/FileReceiver.h"
#include "deskflow/filetransfer/FileSender.h"

#include <QTemporaryDir>

#include <fstream>
#include <sstream>

using namespace deskflow::filetransfer;
namespace fs = std::filesystem;

namespace {
void writeFile(const fs::path &path, const std::string &content)
{
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << content;
}

std::string readAll(const fs::path &path)
{
  std::ifstream in(path, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}
} // namespace

void FileSenderTests::loopbackReproducesFiles()
{
  QTemporaryDir src;
  QTemporaryDir dst;
  const fs::path root = src.path().toStdWString();
  std::string big(kFileChunkBytes * 2 + 123, '\0');
  for (size_t i = 0; i < big.size(); ++i)
    big[i] = static_cast<char>(i % 251);
  writeFile(root / "folder" / "big.bin", big);
  writeFile(root / "folder" / "empty.txt", "");
  writeFile(root / "one.txt", "hello");

  FileOfferRegistry registry;
  const auto &manifest = registry.createOffer({pathToUtf8(root / "folder"), pathToUtf8(root / "one.txt")});
  const fs::path out = fs::path(dst.path().toStdWString()) / manifest.id;
  FileReceiver receiver(manifest, out);
  QVERIFY(receiver.begin());

  size_t maxPayload = 0;
  FileSender sender(*registry.find(manifest.id), [&](ChunkType type, const std::string &payload) {
    maxPayload = std::max(maxPayload, payload.size());
    receiver.onChunk(type, payload);
  });
  int guard = 0;
  while (!sender.done() && ++guard < 1000)
    sender.sendNext();

  QCOMPARE(receiver.state(), FileReceiver::State::Completed);
  QVERIFY(maxPayload <= kFileChunkBytes);
  QCOMPARE(readAll(out / "folder" / "big.bin"), big);
  QCOMPARE(readAll(out / "folder" / "empty.txt"), std::string());
  QCOMPARE(readAll(out / "one.txt"), std::string("hello"));
}

void FileSenderTests::oneMessagePerCall()
{
  QTemporaryDir src;
  const fs::path file = fs::path(src.path().toStdWString()) / "a.txt";
  writeFile(file, "abc");
  FileOfferRegistry registry;
  const auto &manifest = registry.createOffer({pathToUtf8(file)});
  std::vector<ChunkType> sent;
  FileSender sender(*registry.find(manifest.id), [&](ChunkType type, const std::string &) { sent.push_back(type); });
  sender.sendNext();
  QCOMPARE(sent.size(), size_t(1));
  sender.sendNext();
  sender.sendNext();
  QVERIFY(sender.done());
  const std::vector<ChunkType> expected = {ChunkType::FileStart, ChunkType::Data, ChunkType::End};
  QCOMPARE(sent, expected);
}

void FileSenderTests::missingFileSendsError()
{
  QTemporaryDir src;
  const fs::path file = fs::path(src.path().toStdWString()) / "a.txt";
  writeFile(file, "abc");
  FileOfferRegistry registry;
  const auto &manifest = registry.createOffer({pathToUtf8(file)});
  fs::remove(file);
  std::vector<ChunkType> sent;
  FileSender sender(*registry.find(manifest.id), [&](ChunkType type, const std::string &) { sent.push_back(type); });
  sender.sendNext();
  QVERIFY(sender.done());
  QCOMPARE(sent.back(), ChunkType::Error);
}

QTEST_MAIN(FileSenderTests)
```

Rejestracja `create_test(NAME FileSenderTests ...)`.

- [ ] **Step 2: Test ma nie przejść.**

- [ ] **Step 3: Implementacja**

`FileSender.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/filetransfer/FileOfferRegistry.h"
#include "deskflow/filetransfer/FileTransferTypes.h"

#include <fstream>
#include <functional>
#include <string>

namespace deskflow::filetransfer {

class FileSender
{
public:
  using SendFn = std::function<void(ChunkType, const std::string &)>;

  FileSender(Offer offer, SendFn send);

  //! Sends exactly one message; call again after the stream was flushed
  void sendNext();
  bool done() const
  {
    return m_done;
  }

private:
  void error(const std::string &text);

  Offer m_offer;
  SendFn m_send;
  size_t m_index = 0;
  std::ifstream m_in;
  bool m_open = false;
  uint64_t m_remaining = 0;
  bool m_done = false;
};

} // namespace deskflow::filetransfer
```

`FileSender.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileSender.h"

#include "base/Log.h"

namespace deskflow::filetransfer {

FileSender::FileSender(Offer offer, SendFn send) : m_offer(std::move(offer)), m_send(std::move(send))
{
}

void FileSender::error(const std::string &text)
{
  LOG_WARN("file transfer: %s", text.c_str());
  m_in.close();
  m_done = true;
  m_send(ChunkType::Error, text);
}

void FileSender::sendNext()
{
  if (m_done)
    return;

  if (!m_open) {
    const auto &entries = m_offer.manifest.entries;
    while (m_index < entries.size() && entries[m_index].isDir)
      ++m_index;
    if (m_index >= entries.size()) {
      m_done = true;
      m_send(ChunkType::End, {});
      return;
    }
    const auto &entry = entries[m_index];
    m_in.open(m_offer.sources[m_index], std::ios::binary);
    if (!m_in) {
      error("cannot read " + entry.relPath);
      return;
    }
    m_open = true;
    m_remaining = entry.size;
    m_send(ChunkType::FileStart, std::to_string(entry.size) + " " + entry.relPath);
    if (m_remaining == 0) {
      m_in.close();
      m_open = false;
      ++m_index;
    }
    return;
  }

  std::string buffer(static_cast<size_t>(std::min<uint64_t>(kFileChunkBytes, m_remaining)), '\0');
  m_in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
  if (static_cast<size_t>(m_in.gcount()) != buffer.size()) {
    error("cannot read " + m_offer.manifest.entries[m_index].relPath);
    return;
  }
  m_remaining -= buffer.size();
  m_send(ChunkType::Data, buffer);
  if (m_remaining == 0) {
    m_in.close();
    m_open = false;
    ++m_index;
  }
}

} // namespace deskflow::filetransfer
```

CMake: `filetransfer/FileSender.cpp/.h`.

- [ ] **Step 4: Testy** - PASS.
- [ ] **Step 5: Commit** - `feat(files): nadawca plików w kawałkach 64 KB`.

---

### Task 5: Most schowek <-> łącze

**Files:**
- Create: `src/lib/deskflow/filetransfer/FileClipboardBridge.h/.cpp`
- Test: `src/unittests/deskflow/FileClipboardBridgeTests.h/.cpp`

**Interfaces:**
- Consumes: Tasks 1-2, `Clipboard`, `IClipboard`.
- Produces: `void toWire(const IClipboard &local, IClipboard &wire, FileOfferRegistry &registry)`; `std::optional<FileManifest> fromWire(const IClipboard &wire, IClipboard &local)`; `void setLocalFiles(IClipboard &local, const std::vector<std::string> &paths)`; `bool isIncomingPath(const std::string &utf8Path)`.

- [ ] **Step 1: Test**

`FileClipboardBridgeTests.h` (sloty: `toWireReplacesPathsWithManifest`, `toWireKeepsText`, `toWireSkipsIncoming`, `fromWireSplitsManifest`, `fromWireWithoutFiles`, `setLocalFilesJoinsPaths`; `Log m_log;`).

`FileClipboardBridgeTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileClipboardBridgeTests.h"

#include "deskflow/Clipboard.h"
#include "deskflow/filetransfer/FileClipboardBridge.h"

#include <QTemporaryDir>

#include <fstream>

using namespace deskflow::filetransfer;
namespace fs = std::filesystem;
using Format = IClipboard::Format;

namespace {
void fill(Clipboard &clipboard, std::initializer_list<std::pair<Format, std::string>> data)
{
  clipboard.open(0);
  clipboard.empty();
  for (const auto &[format, value] : data)
    clipboard.add(format, value);
  clipboard.close();
}

std::string get(const IClipboard &clipboard, Format format)
{
  clipboard.open(0);
  auto value = clipboard.has(format) ? clipboard.get(format) : std::string();
  clipboard.close();
  return value;
}

bool has(const IClipboard &clipboard, Format format)
{
  clipboard.open(0);
  const bool result = clipboard.has(format);
  clipboard.close();
  return result;
}
} // namespace

void FileClipboardBridgeTests::toWireReplacesPathsWithManifest()
{
  QTemporaryDir tmp;
  const fs::path file = fs::path(tmp.path().toStdWString()) / "a.txt";
  std::ofstream(file) << "abc";
  Clipboard local;
  fill(local, {{Format::Files, pathToUtf8(file)}});
  Clipboard wire;
  FileOfferRegistry registry;
  toWire(local, wire, registry);
  const auto manifest = parseManifest(get(wire, Format::Files));
  QVERIFY(manifest.has_value());
  QCOMPARE(manifest->entries.size(), size_t(1));
  QVERIFY(registry.find(manifest->id) != nullptr);
}

void FileClipboardBridgeTests::toWireKeepsText()
{
  Clipboard local;
  fill(local, {{Format::Text, "hello"}});
  Clipboard wire;
  FileOfferRegistry registry;
  toWire(local, wire, registry);
  QCOMPARE(get(wire, Format::Text), std::string("hello"));
  QVERIFY(!has(wire, Format::Files));
}

void FileClipboardBridgeTests::toWireSkipsIncoming()
{
  const auto path = pathToUtf8(incomingRoot() / "someid" / "a.txt");
  QVERIFY(isIncomingPath(path));
  Clipboard local;
  fill(local, {{Format::Files, path}, {Format::Text, "t"}});
  Clipboard wire;
  FileOfferRegistry registry;
  toWire(local, wire, registry);
  QVERIFY(!has(wire, Format::Files));
  QCOMPARE(get(wire, Format::Text), std::string("t"));
}

void FileClipboardBridgeTests::fromWireSplitsManifest()
{
  FileManifest m;
  m.id = std::string(32, 'b');
  m.totalSize = 1;
  m.entries = {{"a.txt", 1, false}};
  Clipboard wire;
  fill(wire, {{Format::Files, serializeManifest(m)}, {Format::Text, "x"}});
  Clipboard local;
  const auto manifest = fromWire(wire, local);
  QVERIFY(manifest.has_value());
  QCOMPARE(manifest->id, m.id);
  QVERIFY(!has(local, Format::Files));
  QCOMPARE(get(local, Format::Text), std::string("x"));
}

void FileClipboardBridgeTests::fromWireWithoutFiles()
{
  Clipboard wire;
  fill(wire, {{Format::Text, "x"}});
  Clipboard local;
  QVERIFY(!fromWire(wire, local).has_value());
  QCOMPARE(get(local, Format::Text), std::string("x"));
}

void FileClipboardBridgeTests::setLocalFilesJoinsPaths()
{
  Clipboard local;
  setLocalFiles(local, {"C:/a.txt", "C:/dir"});
  QCOMPARE(get(local, Format::Files), std::string("C:/a.txt\nC:/dir"));
}

QTEST_MAIN(FileClipboardBridgeTests)
```

Rejestracja `create_test(NAME FileClipboardBridgeTests ...)`.

- [ ] **Step 2: Test ma nie przejść.**

- [ ] **Step 3: Implementacja**

`FileClipboardBridge.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/IClipboard.h"
#include "deskflow/filetransfer/FileManifest.h"
#include "deskflow/filetransfer/FileOfferRegistry.h"

#include <optional>
#include <string>
#include <vector>

namespace deskflow::filetransfer {

//! Copies local to wire; local file paths become a manifest (or are dropped if they are received files)
void toWire(const IClipboard &local, IClipboard &wire, FileOfferRegistry &registry);

//! Copies wire to local without the Files format; returns the manifest when there is one
std::optional<FileManifest> fromWire(const IClipboard &wire, IClipboard &local);

//! Replaces local with just the given file paths
void setLocalFiles(IClipboard &local, const std::vector<std::string> &paths);

bool isIncomingPath(const std::string &utf8Path);

} // namespace deskflow::filetransfer
```

`FileClipboardBridge.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileClipboardBridge.h"

#include "base/Log.h"
#include "deskflow/filetransfer/FileTransferTypes.h"

#include <algorithm>
#include <cctype>

namespace deskflow::filetransfer {

namespace {

using Format = IClipboard::Format;

std::vector<std::string> splitPaths(const std::string &text)
{
  std::vector<std::string> paths;
  size_t start = 0;
  while (start < text.size()) {
    auto end = text.find('\n', start);
    if (end == std::string::npos)
      end = text.size();
    if (end > start)
      paths.push_back(text.substr(start, end - start));
    start = end + 1;
  }
  return paths;
}

std::string lowerGeneric(const std::filesystem::path &path)
{
  auto text = genericUtf8(path.lexically_normal());
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
  return text;
}

//! Copies every format except Files from src to dst, then adds files (if not empty); src and dst are opened here
void copyWithFiles(const IClipboard &src, IClipboard &dst, const std::optional<std::string> &files)
{
  if (!src.open(src.getTime()))
    return;
  if (dst.open(src.getTime())) {
    dst.empty();
    for (int f = 0; f < static_cast<int>(Format::TotalFormats); ++f) {
      const auto format = static_cast<Format>(f);
      if (format != Format::Files && src.has(format))
        dst.add(format, src.get(format));
    }
    if (files && !files->empty())
      dst.add(Format::Files, *files);
    dst.close();
  }
  src.close();
}

} // namespace

bool isIncomingPath(const std::string &utf8Path)
{
  const auto root = lowerGeneric(incomingRoot()) + "/";
  return lowerGeneric(pathFromUtf8(utf8Path)).starts_with(root);
}

void toWire(const IClipboard &local, IClipboard &wire, FileOfferRegistry &registry)
{
  std::optional<std::string> files;
  if (local.open(local.getTime())) {
    if (local.has(Format::Files))
      files = local.get(Format::Files);
    local.close();
  }

  if (files) {
    const auto paths = splitPaths(*files);
    const bool allIncoming = !paths.empty() && std::all_of(paths.begin(), paths.end(), isIncomingPath);
    if (paths.empty() || allIncoming) {
      files.reset();
    } else {
      const auto &manifest = registry.createOffer(paths);
      LOG_DEBUG("file transfer: offering %zu entries, %llu bytes", manifest.entries.size(), manifest.totalSize);
      files = serializeManifest(manifest);
    }
  }
  copyWithFiles(local, wire, files);
}

std::optional<FileManifest> fromWire(const IClipboard &wire, IClipboard &local)
{
  std::optional<FileManifest> manifest;
  if (wire.open(wire.getTime())) {
    if (wire.has(Format::Files)) {
      manifest = parseManifest(wire.get(Format::Files));
      if (!manifest)
        LOG_WARN("file transfer: ignoring invalid manifest");
    }
    wire.close();
  }
  copyWithFiles(wire, local, std::nullopt);
  return manifest;
}

void setLocalFiles(IClipboard &local, const std::vector<std::string> &paths)
{
  std::string joined;
  for (const auto &path : paths) {
    if (!joined.empty())
      joined += "\n";
    joined += path;
  }
  if (local.open(0)) {
    local.empty();
    local.add(Format::Files, joined);
    local.close();
  }
}

} // namespace deskflow::filetransfer
```

CMake: `filetransfer/FileClipboardBridge.cpp/.h`.

- [ ] **Step 4: Testy** - PASS.
- [ ] **Step 5: Commit** - `feat(files): most schowek-łącze dla plików`.

---

### Task 6: Konwerter `CF_HDROP` (Windows)

**Files:**
- Create: `src/lib/platform/MSWindowsClipboardFilesConverter.h/.cpp`
- Modify: `src/lib/platform/MSWindowsClipboard.cpp:30-32`, `src/lib/platform/CMakeLists.txt` (blok WIN32), `cmake/Libraries.cmake:13`
- Test: `src/unittests/platform/MSWindowsClipboardFilesConverterTests.h/.cpp`, `src/unittests/platform/CMakeLists.txt`

**Interfaces:**
- Produces: `class MSWindowsClipboardFilesConverter : public IMSWindowsClipboardConverter` (`getFormat() -> Files`, `getWin32Format() -> CF_HDROP`, `fromIClipboard(paths) -> HGLOBAL DROPFILES`, `toIClipboard(HANDLE) -> paths`).

- [ ] **Step 1: Test** (bez systemowego schowka - konwersja w pamięci)

`MSWindowsClipboardFilesConverterTests.h` (sloty: `roundTrip`, `unicodePaths`, `emptyGivesNull`; `Log m_log;`).

`MSWindowsClipboardFilesConverterTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "MSWindowsClipboardFilesConverterTests.h"

#include "platform/MSWindowsClipboardFilesConverter.h"

void MSWindowsClipboardFilesConverterTests::roundTrip()
{
  MSWindowsClipboardFilesConverter converter;
  QCOMPARE(converter.getWin32Format(), UINT(CF_HDROP));
  const std::string paths = "C:\\data\\a.txt\nC:\\data\\folder";
  HANDLE handle = converter.fromIClipboard(paths);
  QVERIFY(handle != nullptr);
  QCOMPARE(converter.toIClipboard(handle), paths);
  GlobalFree(handle);
}

void MSWindowsClipboardFilesConverterTests::unicodePaths()
{
  MSWindowsClipboardFilesConverter converter;
  const std::string paths = "C:\\dokumenty\\zażółć gęślą jaźń.txt";
  HANDLE handle = converter.fromIClipboard(paths);
  QCOMPARE(converter.toIClipboard(handle), paths);
  GlobalFree(handle);
}

void MSWindowsClipboardFilesConverterTests::emptyGivesNull()
{
  MSWindowsClipboardFilesConverter converter;
  QVERIFY(converter.fromIClipboard("") == nullptr);
}

QTEST_MAIN(MSWindowsClipboardFilesConverterTests)
```

(Plik `.cpp` testu zapisz w UTF-8; MSVC kompiluje z `/utf-8` - sprawdź w `CMakeLists.txt` głównym `rg -n "utf-8" CMakeLists.txt cmake`; jeśli brak, zamień literał na `"C:\\dokumenty\\za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87.txt"`.)

Rejestracja w bloku `if (WIN32)`:

```cmake
  create_test(
    NAME MSWindowsClipboardFilesConverterTests
    DEPENDS platform
    LIBS base arch
    SOURCE MSWindowsClipboardFilesConverterTests.cpp
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/src/lib/platform"
  )
```

- [ ] **Step 2: Test ma nie przejść.**

- [ ] **Step 3: Implementacja**

`MSWindowsClipboardFilesConverter.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "platform/MSWindowsClipboard.h"

//! Convert between CF_HDROP and a newline separated list of UTF-8 paths
class MSWindowsClipboardFilesConverter : public IMSWindowsClipboardConverter
{
public:
  MSWindowsClipboardFilesConverter() = default;
  ~MSWindowsClipboardFilesConverter() override = default;

  IClipboard::Format getFormat() const override;
  UINT getWin32Format() const override;
  HANDLE fromIClipboard(const std::string &) const override;
  std::string toIClipboard(HANDLE) const override;
};
```

`MSWindowsClipboardFilesConverter.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "platform/MSWindowsClipboardFilesConverter.h"

#include <shellapi.h>
#include <shlobj.h>

#include <cstring>
#include <vector>

namespace {

std::wstring toWide(const std::string &utf8)
{
  if (utf8.empty())
    return {};
  const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  std::wstring out(size, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), size);
  return out;
}

std::string toUtf8(const std::wstring &wide)
{
  if (wide.empty())
    return {};
  const int size =
      WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
  std::string out(size, '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), size, nullptr, nullptr);
  return out;
}

} // namespace

IClipboard::Format MSWindowsClipboardFilesConverter::getFormat() const
{
  return IClipboard::Format::Files;
}

UINT MSWindowsClipboardFilesConverter::getWin32Format() const
{
  return CF_HDROP;
}

HANDLE MSWindowsClipboardFilesConverter::fromIClipboard(const std::string &data) const
{
  // DROPFILES header followed by double-null terminated list of wide paths
  std::wstring list;
  size_t start = 0;
  while (start < data.size()) {
    auto end = data.find('\n', start);
    if (end == std::string::npos)
      end = data.size();
    if (end > start) {
      auto path = toWide(data.substr(start, end - start));
      for (auto &c : path) {
        if (c == L'/')
          c = L'\\';
      }
      list += path;
      list.push_back(L'\0');
    }
    start = end + 1;
  }
  if (list.empty())
    return nullptr;
  list.push_back(L'\0');

  const size_t bytes = sizeof(DROPFILES) + list.size() * sizeof(wchar_t);
  HGLOBAL handle = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
  if (handle == nullptr)
    return nullptr;
  auto *drop = static_cast<DROPFILES *>(GlobalLock(handle));
  drop->pFiles = sizeof(DROPFILES);
  drop->fWide = TRUE;
  std::memcpy(reinterpret_cast<char *>(drop) + sizeof(DROPFILES), list.data(), list.size() * sizeof(wchar_t));
  GlobalUnlock(handle);
  return handle;
}

std::string MSWindowsClipboardFilesConverter::toIClipboard(HANDLE data) const
{
  auto drop = static_cast<HDROP>(data);
  const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
  std::string out;
  for (UINT i = 0; i < count; ++i) {
    const UINT length = DragQueryFileW(drop, i, nullptr, 0);
    std::wstring path(length + 1, L'\0');
    DragQueryFileW(drop, i, path.data(), length + 1);
    path.resize(length);
    if (!out.empty())
      out += "\n";
    out += toUtf8(path);
  }
  return out;
}
```

Rejestracja konwertera - `MSWindowsClipboard.cpp`, po `m_converters.push_back(new MSWindowsClipboardHTMLConverter);`:

```cpp
  m_converters.push_back(new MSWindowsClipboardFilesConverter);
```

(+ `#include "platform/MSWindowsClipboardFilesConverter.h"`). Do `PLATFORM_SOURCES` (WIN32) dopisz `MSWindowsClipboardFilesConverter.cpp/.h`. W `cmake/Libraries.cmake:13` dopisz `Shell32` do listy (`... Shlwapi version Shell32`).

- [ ] **Step 4: Testy** - PASS, w tym istniejące `MSWindowsClipboardTests`.
- [ ] **Step 5: Commit** - `feat(win): konwerter schowka CF_HDROP`.

---

### Task 7: Endpoint transferu i komunikaty protokołu

**Files:**
- Create: `src/lib/deskflow/filetransfer/FileTransferEndpoint.h/.cpp`
- Modify: `src/lib/deskflow/ProtocolTypes.h` (obok `kMsgDFileTransfer`, linia ~1065), `ProtocolTypes.cpp:47`
- Test: `src/unittests/deskflow/FileTransferEndpointTests.h/.cpp`

**Interfaces:**
- Consumes: Tasks 1-5.
- Produces: `extern const char *const kMsgDFileRequest; extern const char *const kMsgDFileChunk;`; `class FileTransferEndpoint { using RequestFn = std::function<void(const std::string &id)>; using ChunkFn = std::function<void(ChunkType, const std::string &)>; using CompletedFn = std::function<void(const std::vector<std::string> &)>; using NotifyFn = std::function<void(const QString &)>; FileTransferEndpoint(IEventQueue *events, deskflow::IStream *stream, FileOfferRegistry &registry, RequestFn sendRequest, ChunkFn sendChunk, NotifyFn notify = {}); ~FileTransferEndpoint(); void startReceive(const FileManifest &, CompletedFn); void onRequest(const std::string &id); void onChunk(ChunkType, std::string_view); void onFlushed(); bool isReceiving() const; std::filesystem::path incomingFolder() const; void setIncomingFolder(std::filesystem::path); }`.
- Powiadomienie: `notify("<stan>|<pliki>|<bajty>|<tekst>")`, stany `started`, `done`, `tooLarge`, `failed`. Domyślne `notify` = `ipcSendToClient("fileTransfer", text)`.

- [ ] **Step 1: Test** (dwa endpointy połączone w pamięci, bez kolejki zdarzeń i strumienia)

`FileTransferEndpointTests.h` (sloty: `transfersBetweenEndpoints`, `tooLargeOnlyNotifies`, `unknownOfferFails`, `newManifestReplacesOld`; `Log m_log;`).

`FileTransferEndpointTests.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileTransferEndpointTests.h"

#include "deskflow/filetransfer/FileTransferEndpoint.h"

#include <QTemporaryDir>

#include <fstream>

using namespace deskflow::filetransfer;
namespace fs = std::filesystem;

namespace {
struct Pair
{
  FileOfferRegistry senderRegistry;
  FileOfferRegistry receiverRegistry;
  std::unique_ptr<FileTransferEndpoint> sender;
  std::unique_ptr<FileTransferEndpoint> receiver;
  QStringList notes;

  explicit Pair(const fs::path &incoming)
  {
    sender = std::make_unique<FileTransferEndpoint>(
        nullptr, nullptr, senderRegistry, [](const std::string &) {},
        [this](ChunkType type, const std::string &payload) { receiver->onChunk(type, payload); }
    );
    receiver = std::make_unique<FileTransferEndpoint>(
        nullptr, nullptr, receiverRegistry, [this](const std::string &id) { sender->onRequest(id); },
        [](ChunkType, const std::string &) {}, [this](const QString &note) { notes << note; }
    );
    receiver->setIncomingFolder(incoming);
  }

  void pump()
  {
    for (int i = 0; i < 1000; ++i)
      sender->onFlushed();
  }
};
} // namespace

void FileTransferEndpointTests::transfersBetweenEndpoints()
{
  QTemporaryDir src;
  QTemporaryDir dst;
  const fs::path file = fs::path(src.path().toStdWString()) / "a.txt";
  std::ofstream(file, std::ios::binary) << "payload";
  Pair pair(dst.path().toStdWString());
  const auto manifest = pair.senderRegistry.createOffer({pathToUtf8(file)});

  std::vector<std::string> completed;
  pair.receiver->startReceive(manifest, [&](const auto &paths) { completed = paths; });
  pair.pump();

  QCOMPARE(completed.size(), size_t(1));
  QVERIFY(fs::exists(pathFromUtf8(completed[0])));
  QVERIFY(pair.notes.first().startsWith("started|1|7|"));
  QVERIFY(pair.notes.last().startsWith("done|1|7|"));
}

void FileTransferEndpointTests::tooLargeOnlyNotifies()
{
  QTemporaryDir dst;
  Pair pair(dst.path().toStdWString());
  FileManifest m;
  m.id = std::string(32, 'c');
  m.tooLarge = true;
  m.totalSize = 300ull * 1024 * 1024;
  bool called = false;
  pair.receiver->startReceive(m, [&](const auto &) { called = true; });
  QVERIFY(!called);
  QVERIFY(!pair.receiver->isReceiving());
  QVERIFY(pair.notes.last().startsWith("tooLarge|0|314572800|"));
}

void FileTransferEndpointTests::unknownOfferFails()
{
  QTemporaryDir dst;
  Pair pair(dst.path().toStdWString());
  FileManifest m;
  m.id = std::string(32, 'd');
  m.totalSize = 1;
  m.entries = {{"a.txt", 1, false}};
  pair.receiver->startReceive(m, [](const auto &) {});
  QVERIFY(!pair.receiver->isReceiving());
  QVERIFY(pair.notes.last().startsWith("failed|"));
}

void FileTransferEndpointTests::newManifestReplacesOld()
{
  QTemporaryDir src;
  QTemporaryDir dst;
  const fs::path a = fs::path(src.path().toStdWString()) / "a.txt";
  const fs::path b = fs::path(src.path().toStdWString()) / "b.txt";
  std::ofstream(a, std::ios::binary) << "aaaa";
  std::ofstream(b, std::ios::binary) << "bb";
  Pair pair(dst.path().toStdWString());
  const auto first = pair.senderRegistry.createOffer({pathToUtf8(a)});
  const auto second = pair.senderRegistry.createOffer({pathToUtf8(b)});

  std::vector<std::string> completed;
  pair.receiver->startReceive(first, [&](const auto &) { QFAIL("old transfer must not complete"); });
  pair.receiver->startReceive(second, [&](const auto &paths) { completed = paths; });
  pair.pump();
  QCOMPARE(completed.size(), size_t(1));
  QVERIFY(completed[0].ends_with("b.txt"));
}

QTEST_MAIN(FileTransferEndpointTests)
```

Uwaga do testu: w `Pair` nadawca jest jeden na endpoint. W `newManifestReplacesOld` pierwsze żądanie uruchamia nadawcę dla `first`, drugie go zastępuje (endpoint nadawcy trzyma tylko najnowszego `FileSender`), a odbiorca odrzuca kawałki starego transferu, bo porzucił jego `FileReceiver`. Kawałki przychodzą synchronicznie w `pump()`, więc po zastąpieniu leci tylko `b.txt`.

Rejestracja `create_test(NAME FileTransferEndpointTests ...)`.

- [ ] **Step 2: Test ma nie przejść.**

- [ ] **Step 3: Komunikaty protokołu**

`ProtocolTypes.cpp` po `kMsgDDragInfo`:

```cpp
const char *const kMsgDFileRequest = "DFRQ%s";
const char *const kMsgDFileChunk = "DFCH%1i%s";
```

`ProtocolTypes.h` po deklaracji `kMsgDDragInfo` (sekcja `protocol_files`):

```cpp
/**
 * @brief File copy: request the files of a clipboard manifest
 * **Format**: `"DFRQ%s"` - manifest id
 * **Direction**: receiver -> owner of the clipboard (both ways)
 */
extern const char *const kMsgDFileRequest;

/**
 * @brief File copy: one piece of an offer
 * **Format**: `"DFCH%1i%s"` - type (1 file start "<size> <path>", 2 data, 3 end, 4 error text), payload
 * **Direction**: owner -> receiver (both ways)
 */
extern const char *const kMsgDFileChunk;
```

- [ ] **Step 4: Endpoint**

`FileTransferEndpoint.h`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "deskflow/filetransfer/FileManifest.h"
#include "deskflow/filetransfer/FileOfferRegistry.h"
#include "deskflow/filetransfer/FileReceiver.h"
#include "deskflow/filetransfer/FileSender.h"

#include <QString>

#include <functional>
#include <memory>

class IEventQueue;
class EventQueueTimer;
namespace deskflow {
class IStream;
}

namespace deskflow::filetransfer {

//! File copy over one Deskflow connection: serves our offers and downloads the peer's
class FileTransferEndpoint
{
public:
  using RequestFn = std::function<void(const std::string &id)>;
  using ChunkFn = std::function<void(ChunkType, const std::string &)>;
  using CompletedFn = std::function<void(const std::vector<std::string> &paths)>;
  using NotifyFn = std::function<void(const QString &)>;

  //! events and stream may be null (tests): then there is no timeout and onFlushed must be called by hand
  FileTransferEndpoint(
      IEventQueue *events, deskflow::IStream *stream, FileOfferRegistry &registry, RequestFn sendRequest,
      ChunkFn sendChunk, NotifyFn notify = {}
  );
  ~FileTransferEndpoint();

  void startReceive(const FileManifest &manifest, CompletedFn onCompleted);
  void onRequest(const std::string &id);
  void onChunk(ChunkType type, std::string_view payload);
  void onFlushed();

  bool isReceiving() const;
  void setIncomingFolder(std::filesystem::path folder)
  {
    m_incoming = std::move(folder);
  }

private:
  void notify(const QString &state, const FileManifest &manifest, const QString &text = {});
  void finishReceive();
  void restartTimeout();
  void stopTimeout();

  IEventQueue *m_events;
  deskflow::IStream *m_stream;
  FileOfferRegistry &m_registry;
  RequestFn m_sendRequest;
  ChunkFn m_sendChunk;
  NotifyFn m_notify;
  std::filesystem::path m_incoming = incomingRoot();
  std::unique_ptr<FileSender> m_sender;
  std::unique_ptr<FileReceiver> m_receiver;
  CompletedFn m_onCompleted;
  EventQueueTimer *m_timer = nullptr;
};

} // namespace deskflow::filetransfer
```

`FileTransferEndpoint.cpp`:

```cpp
/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileTransferEndpoint.h"

#include "base/IEventQueue.h"
#include "base/Log.h"
#include "deskflow/ipc/CoreIpc.h"
#include "io/IStream.h"

namespace deskflow::filetransfer {

FileTransferEndpoint::FileTransferEndpoint(
    IEventQueue *events, deskflow::IStream *stream, FileOfferRegistry &registry, RequestFn sendRequest,
    ChunkFn sendChunk, NotifyFn notify
)
    : m_events(events),
      m_stream(stream),
      m_registry(registry),
      m_sendRequest(std::move(sendRequest)),
      m_sendChunk(std::move(sendChunk)),
      m_notify(notify ? std::move(notify) : [](const QString &text) { ipcSendToClient("fileTransfer", text); })
{
  if (m_events && m_stream) {
    m_events->addHandler(EventTypes::StreamOutputFlushed, m_stream->getEventTarget(), [this](const auto &) {
      onFlushed();
    });
  }
}

FileTransferEndpoint::~FileTransferEndpoint()
{
  stopTimeout();
  if (m_events && m_stream)
    m_events->removeHandler(EventTypes::StreamOutputFlushed, m_stream->getEventTarget());
  if (m_receiver)
    m_receiver->abort("connection closed");
}

bool FileTransferEndpoint::isReceiving() const
{
  return m_receiver && m_receiver->state() == FileReceiver::State::Receiving;
}

void FileTransferEndpoint::notify(const QString &state, const FileManifest &manifest, const QString &text)
{
  qsizetype files = 0;
  for (const auto &entry : manifest.entries)
    files += entry.isDir ? 0 : 1;
  m_notify(QStringLiteral("%1|%2|%3|%4").arg(state).arg(files).arg(manifest.totalSize).arg(text));
}

void FileTransferEndpoint::startReceive(const FileManifest &manifest, CompletedFn onCompleted)
{
  if (m_receiver) {
    m_receiver->abort("replaced by a newer copy");
    m_receiver.reset();
  }
  stopTimeout();

  if (manifest.tooLarge) {
    notify(QStringLiteral("tooLarge"), manifest);
    return;
  }

  cleanupOldIncoming(m_incoming, std::chrono::hours(24), manifest.id);
  m_receiver = std::make_unique<FileReceiver>(manifest, m_incoming / manifest.id);
  if (!m_receiver->begin()) {
    notify(QStringLiteral("failed"), manifest, QString::fromStdString(m_receiver->error()));
    m_receiver.reset();
    return;
  }
  m_onCompleted = std::move(onCompleted);
  notify(QStringLiteral("started"), manifest);
  restartTimeout();
  m_sendRequest(manifest.id);
}

void FileTransferEndpoint::onRequest(const std::string &id)
{
  const auto *offer = m_registry.find(id);
  if (offer == nullptr) {
    LOG_WARN("file transfer: request for unknown offer %s", id.c_str());
    m_sendChunk(ChunkType::Error, "unknown offer");
    return;
  }
  LOG_INFO("file transfer: sending %zu entries", offer->manifest.entries.size());
  m_sender = std::make_unique<FileSender>(*offer, m_sendChunk);
  m_sender->sendNext();
}

void FileTransferEndpoint::onFlushed()
{
  if (m_sender && !m_sender->done())
    m_sender->sendNext();
}

void FileTransferEndpoint::onChunk(ChunkType type, std::string_view payload)
{
  if (!isReceiving())
    return;
  m_receiver->onChunk(type, payload);
  if (m_receiver->state() == FileReceiver::State::Receiving) {
    restartTimeout();
    return;
  }
  finishReceive();
}

void FileTransferEndpoint::finishReceive()
{
  stopTimeout();
  auto receiver = std::move(m_receiver);
  auto onCompleted = std::move(m_onCompleted);
  if (receiver->state() == FileReceiver::State::Completed) {
    LOG_INFO("file transfer: received %llu bytes", receiver->receivedBytes());
    notify(QStringLiteral("done"), receiver->manifest());
    if (onCompleted)
      onCompleted(receiver->topLevelPaths());
  } else {
    notify(QStringLiteral("failed"), receiver->manifest(), QString::fromStdString(receiver->error()));
  }
}

void FileTransferEndpoint::restartTimeout()
{
  if (!m_events)
    return;
  stopTimeout();
  m_timer = m_events->newOneShotTimer(kReceiveTimeoutSeconds, nullptr);
  m_events->addHandler(EventTypes::Timer, m_timer, [this](const auto &) {
    // the queue does not delete a fired one-shot timer, and this handler must not remove itself while running
    m_staleTimer = m_timer;
    m_timer = nullptr;
    if (isReceiving()) {
      m_receiver->abort("timed out");
      finishReceive();
    }
  });
}

void FileTransferEndpoint::stopTimeout()
{
  if (m_events && m_timer) {
    m_events->removeHandler(EventTypes::Timer, m_timer);
    m_events->deleteTimer(m_timer);
  }
  m_timer = nullptr;
}

} // namespace deskflow::filetransfer
```

Przed Step 5 sprawdź w `src/lib/base/EventQueue.cpp` (`newOneShotTimer`, obsługa `Timer`), czy kolejka sama usuwa timer jednorazowy po odpaleniu. Jeśli **nie**, w handlerze zamiast `m_timer = nullptr;` wywołaj `stopTimeout();` (usuń handler i timer) przed `abort`. Sprawdź też, że `Client.cpp:508` (użycie `newOneShotTimer`) robi tak samo - zastosuj ten sam wzorzec.

`FileTransferEndpoint.cpp/.h` do CMake.

- [ ] **Step 5: Testy** - `FileTransferEndpointTests` PASS, reszta bez regresji.
- [ ] **Step 6: Commit** - `feat(files): endpoint transferu i komunikaty DFRQ/DFCH`.

---

### Task 8: Spięcie z klientem i serwerem

**Files:**
- Modify: `src/lib/client/ServerProxy.h/.cpp`, `src/lib/client/ServerProxy1_8.cpp:39-74`
- Modify: `src/lib/client/Client.cpp:256-261`, `:380-412`
- Modify: `src/lib/server/ClientProxy1_8.h/.cpp`
- Modify: `src/lib/server/Server.h/.cpp:498-504`, `:1450-1490`

**Interfaces:**
- Consumes: Tasks 5, 7.
- Produces: `void ServerProxy::receiveFiles(const FileManifest &, FileTransferEndpoint::CompletedFn)`; `void ClientProxy1_8::receiveFiles(const FileManifest &, FileTransferEndpoint::CompletedFn)`; `void Server::sendClipboardTo(BaseClientProxy *dst, ClipboardID id)`.

Ten etap nie ma nowego testu jednostkowego (wymagałby pełnego połączenia klient-serwer). Weryfikacja: build, wszystkie istniejące testy (szczególnie `ServerTests`, `ServerProxyTests`, `ClientProxyTests`) i testy ręczne w Task 10.

- [ ] **Step 1: Strona klienta - ServerProxy**

`ServerProxy.h`: include `"deskflow/filetransfer/FileTransferEndpoint.h"` i `<memory>`; w sekcji public:

```cpp
  void receiveFiles(
      const deskflow::filetransfer::FileManifest &manifest,
      deskflow::filetransfer::FileTransferEndpoint::CompletedFn onCompleted
  );
```

w sekcji protected (żeby `ServerProxy1_8` miał dostęp):

```cpp
  std::unique_ptr<deskflow::filetransfer::FileTransferEndpoint> m_fileTransfer;
```

`ServerProxy.cpp`, na końcu konstruktora:

```cpp
  using namespace deskflow::filetransfer;
  m_fileTransfer = std::make_unique<FileTransferEndpoint>(
      m_events, m_stream, FileOfferRegistry::instance(),
      [this](const std::string &id) { ProtocolUtil::writef(m_stream, kMsgDFileRequest, &id); },
      [this](ChunkType type, const std::string &payload) {
        ProtocolUtil::writef(m_stream, kMsgDFileChunk, static_cast<uint8_t>(type), &payload);
      }
  );
```

i metoda:

```cpp
void ServerProxy::receiveFiles(
    const deskflow::filetransfer::FileManifest &manifest,
    deskflow::filetransfer::FileTransferEndpoint::CompletedFn onCompleted
)
{
  m_fileTransfer->startReceive(manifest, std::move(onCompleted));
}
```

W destruktorze `ServerProxy`, **przed** usunięciem handlerów strumienia i `m_stream`: `m_fileTransfer.reset();`. (Sprawdź nazwę pola kolejki - `m_events` - w `ServerProxy.h`.)

`ServerProxy1_8::parseMessage` - przed końcowym `else`:

```cpp
  } else if (memcmp(code, kMsgDFileRequest, 4) == 0) {
    std::string id;
    ProtocolUtil::readf(getStream(), kMsgDFileRequest + 4, &id);
    m_fileTransfer->onRequest(id);
  } else if (memcmp(code, kMsgDFileChunk, 4) == 0) {
    uint8_t type = 0;
    std::string payload;
    ProtocolUtil::readf(getStream(), kMsgDFileChunk + 4, &type, &payload);
    m_fileTransfer->onChunk(static_cast<deskflow::filetransfer::ChunkType>(type), payload);
```

- [ ] **Step 2: Strona klienta - Client**

`Client.cpp` includy: `"deskflow/Clipboard.h"` (jeśli brak), `"deskflow/filetransfer/FileClipboardBridge.h"`, `"client/ServerProxy.h"` (jest).

`Client::setClipboard`:

```cpp
void Client::setClipboard(ClipboardID id, const IClipboard *clipboard)
{
  Clipboard local;
  const auto manifest = deskflow::filetransfer::fromWire(*clipboard, local);
  m_computer->setClipboard(id, &local);
  m_ownClipboard[id] = false;
  m_sentClipboard[id] = false;

  if (manifest && m_server != nullptr) {
    m_server->receiveFiles(*manifest, [this, id](const std::vector<std::string> &paths) {
      Clipboard files;
      deskflow::filetransfer::setLocalFiles(files, paths);
      m_computer->setClipboard(id, &files);
    });
  }
}
```

`Client::sendClipboard` - zamień fragment po `m_computer->getClipboard(id, &clipboard);`:

```cpp
  m_computer->getClipboard(id, &clipboard);

  Clipboard wire;
  deskflow::filetransfer::toWire(clipboard, wire, deskflow::filetransfer::FileOfferRegistry::instance());

  // check time
  if (m_timeClipboard[id] == 0 || wire.getTime() != m_timeClipboard[id]) {
    // marshall the data
    std::string data = wire.marshall();
```

i dalej w tej funkcji `clipboard.getTime()` -> `wire.getTime()`, `m_server->onClipboardChanged(id, &clipboard);` -> `m_server->onClipboardChanged(id, &wire);`.

- [ ] **Step 3: Strona serwera - ClientProxy1_8**

`ClientProxy1_8.h`: include `"deskflow/filetransfer/FileTransferEndpoint.h"`, `<memory>`; zmień destruktor na deklarację `~ClientProxy1_8() override;`; public:

```cpp
  void receiveFiles(
      const deskflow::filetransfer::FileManifest &manifest,
      deskflow::filetransfer::FileTransferEndpoint::CompletedFn onCompleted
  );

protected:
  bool parseMessage(const uint8_t *code) override;
```

private: `std::unique_ptr<deskflow::filetransfer::FileTransferEndpoint> m_fileTransfer;`

`ClientProxy1_8.cpp` (konstruktor - dopisz na końcu; pole kolejki w hierarchii `ClientProxy` - sprawdź nazwę, np. `m_events` w `ClientProxy1_0`; jeśli prywatne, użyj parametru konstruktora `events`):

```cpp
  using namespace deskflow::filetransfer;
  m_fileTransfer = std::make_unique<FileTransferEndpoint>(
      events, getStream(), FileOfferRegistry::instance(),
      [this](const std::string &id) { ProtocolUtil::writef(getStream(), kMsgDFileRequest, &id); },
      [this](ChunkType type, const std::string &payload) {
        ProtocolUtil::writef(getStream(), kMsgDFileChunk, static_cast<uint8_t>(type), &payload);
      }
  );
```

```cpp
ClientProxy1_8::~ClientProxy1_8()
{
  m_fileTransfer.reset();
}

void ClientProxy1_8::receiveFiles(
    const deskflow::filetransfer::FileManifest &manifest,
    deskflow::filetransfer::FileTransferEndpoint::CompletedFn onCompleted
)
{
  m_fileTransfer->startReceive(manifest, std::move(onCompleted));
}

bool ClientProxy1_8::parseMessage(const uint8_t *code)
{
  if (memcmp(code, kMsgDFileRequest, 4) == 0) {
    std::string id;
    ProtocolUtil::readf(getStream(), kMsgDFileRequest + 4, &id);
    m_fileTransfer->onRequest(id);
    return true;
  }
  if (memcmp(code, kMsgDFileChunk, 4) == 0) {
    uint8_t type = 0;
    std::string payload;
    ProtocolUtil::readf(getStream(), kMsgDFileChunk + 4, &type, &payload);
    m_fileTransfer->onChunk(static_cast<deskflow::filetransfer::ChunkType>(type), payload);
    return true;
  }
  return ClientProxy1_7::parseMessage(code);
}
```

(`ClientProxy1_7` może nie nadpisywać `parseMessage` - wtedy wywołanie i tak trafi do najbliższej klasy bazowej, która to robi; jeśli kompilator zgłosi niedostępność, wywołaj `ClientProxy1_5::parseMessage(code)` lub tę klasę, która ją deklaruje - `rg -n "parseMessage" src/lib/server/ClientProxy1_*.h`.)

- [ ] **Step 4: Strona serwera - Server**

`Server.h`, private: `void sendClipboardTo(BaseClientProxy *dst, ClipboardID id);`

`Server.cpp` includy: `"deskflow/filetransfer/FileClipboardBridge.h"`, `"server/ClientProxy1_8.h"`.

Nowa metoda:

```cpp
void Server::sendClipboardTo(BaseClientProxy *dst, ClipboardID id)
{
  ClipboardInfo &info = m_clipboards[id];
  if (dst != m_primaryClient) {
    dst->setClipboard(id, &info.m_clipboard);
    return;
  }

  // the primary computer owns this clipboard: its local copy is already the source
  if (info.m_clipboardOwner == m_primaryClient->getName()) {
    return;
  }

  Clipboard local;
  const auto manifest = deskflow::filetransfer::fromWire(info.m_clipboard, local);
  dst->setClipboard(id, &local);
  if (!manifest) {
    return;
  }

  const auto it = m_clients.find(info.m_clipboardOwner);
  auto *owner = it == m_clients.end() ? nullptr : dynamic_cast<ClientProxy1_8 *>(it->second);
  if (owner == nullptr) {
    LOG_WARN("file transfer: clipboard owner \"%s\" cannot send files", info.m_clipboardOwner.c_str());
    return;
  }
  owner->receiveFiles(*manifest, [this, id](const std::vector<std::string> &paths) {
    Clipboard files;
    deskflow::filetransfer::setLocalFiles(files, paths);
    m_primaryClient->setClipboard(id, &files);
  });
}
```

Zamień wywołania:
- w `switchComputer` (linia ~502) `m_active->setClipboard(id, &m_clipboards[id].m_clipboard);` -> `sendClipboardTo(m_active, id);`
- w `onClipboardChanged` (linia ~1489) `m_active->setClipboard(id, &clipboard.m_clipboard);` -> `sendClipboardTo(m_active, id);`

W `onClipboardChanged` zamień `sender->getClipboard(id, &clipboard.m_clipboard);` na:

```cpp
  if (sender == m_primaryClient) {
    Clipboard local;
    sender->getClipboard(id, &local);
    deskflow::filetransfer::toWire(local, clipboard.m_clipboard, deskflow::filetransfer::FileOfferRegistry::instance());
  } else {
    sender->getClipboard(id, &clipboard.m_clipboard);
  }
```

Sprawdź pozostałe wywołania `->setClipboard(` w `Server.cpp` (`rg -n "setClipboard\(" src/lib/server/Server.cpp`) - każde, które może trafić w `m_primaryClient` z danymi z `m_clipboards`, przełącz na `sendClipboardTo`.

- [ ] **Step 5: Build i testy**

`dev.ps1 -Cmd 'cmake --build build; ctest --test-dir build/src/unittests'` - Expected: build OK, testy jak dotąd + nowe PASS (poza `ArchNetworkTests`).

- [ ] **Step 6: Commit** - `feat(files): kopiowanie plików między klientem a serwerem`.

---

### Task 9: Powiadomienia w GUI

**Files:**
- Modify: `src/lib/gui/core/CoreProcess.h` (sygnały), `CoreProcess.cpp:627-666`
- Modify: `src/lib/gui/MainWindow.h/.cpp`

**Interfaces:**
- Consumes: komunikat IPC `fileTransfer` z Task 7 (`"<stan>|<pliki>|<bajty>|<tekst>"`).
- Produces: `void CoreProcess::fileTransfer(const QString &args)` (sygnał); `void MainWindow::handleFileTransfer(const QString &args)`.

- [ ] **Step 1: CoreProcess**

`CoreProcess.h`, w `Q_SIGNALS` po `missingKeyboardLayouts`:

```cpp
  void fileTransfer(const QString &args);
```

`CoreProcess.cpp`, w `onCoreIpcMessageReceived` po gałęzi `missingKeyboardLayouts`:

```cpp
  } else if (command == "fileTransfer") {
    Q_EMIT fileTransfer(args);
```

- [ ] **Step 2: MainWindow**

`MainWindow.h`, private: `void handleFileTransfer(const QString &args);`

`MainWindow.cpp`, w konstruktorze przy innych `connect`:

```cpp
  connect(&m_coreProcess, &CoreProcess::fileTransfer, this, &MainWindow::handleFileTransfer);
  connect(&m_dualClientProcess, &CoreProcess::fileTransfer, this, &MainWindow::handleFileTransfer);
```

Metoda:

```cpp
void MainWindow::handleFileTransfer(const QString &args)
{
  const auto parts = args.split('|');
  if (parts.size() < 4) {
    qWarning() << "bad file transfer notification:" << args;
    return;
  }
  const auto &state = parts.at(0);
  const auto files = parts.at(1).toInt();
  const auto megabytes = QString::number(parts.at(2).toULongLong() / (1024.0 * 1024.0), 'f', 1);
  const auto text = parts.mid(3).join('|');

  QString message;
  auto icon = QSystemTrayIcon::Information;
  if (state == "started") {
    message = tr("Copying %n file(s) (%1 MB)...", nullptr, files).arg(megabytes);
  } else if (state == "done") {
    message = tr("Files ready - press Ctrl+V to paste");
  } else if (state == "tooLarge") {
    message = tr("Too large to copy: %1 MB (limit 100 MB)").arg(megabytes);
    icon = QSystemTrayIcon::Warning;
  } else if (state == "failed") {
    message = tr("Copying files failed: %1").arg(text);
    icon = QSystemTrayIcon::Warning;
  } else {
    return;
  }
  m_trayIcon->showMessage(kAppName, message, icon, 4000);
}
```

(`kAppName` z `common/Constants.h` - jeśli nie jest dołączony w `MainWindow.cpp`, dodaj include.)

- [ ] **Step 3: Build i testy** - jak wyżej.
- [ ] **Step 4: Commit** - `feat(gui): powiadomienia o kopiowaniu plików`.

---

### Task 10: Paczka i testy ręczne

**Files:** brak zmian kodu (poprawki z testów - osobne commity z testem, gdy się da).

- [ ] **Step 1: Paczka Release** (jak w poprzednim planie): build `build-rel`, `windeployqt`, DLL OpenSSL, `deskflow-dual.zip` (nazwa bez zmian - zawiera obie funkcje). Po buildzie: `git checkout -- translations`.

- [ ] **Step 2: Testy ręczne (użytkownik, dwa komputery, tryb dwukierunkowy włączony)**

| # | Scenariusz | Oczekiwane |
|---|---|---|
| 1 | Plik 1 KB A -> B, Ctrl+V w Eksploratorze | plik wklejony, dymek "Files ready" |
| 2 | Folder z podfolderami ~50 MB B -> A | struktura odtworzona |
| 3 | Plik 150 MB | dymek "Too large", nic się nie pobiera |
| 4 | Ruch myszą w trakcie przesyłu ~100 MB | brak odczuwalnych przycięć |
| 5 | Wyjęcie kabla/wyłączenie Wi-Fi w trakcie | dymek o błędzie, brak pozostałości w `%TEMP%\Deskflow\incoming` |
| 6 | Zwykły tekst Ctrl+C/Ctrl+V | działa jak przedtem |
| 7 | Po wklejeniu na B przejście kursorem na A | brak ponownego pobierania tych samych plików |
| 8 | Tryb dwukierunkowy wyłączony (zaległy scenariusz 6 z poprzedniego testu) | Deskflow działa jak oficjalny |

- [ ] **Step 3: Wyniki** do `docs/superpowers/plans/2026-12-10-wyniki-testow-pliki.md`, commit `docs: wyniki testów kopiowania plików`.
