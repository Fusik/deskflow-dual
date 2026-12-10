/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "FileClipboardBridgeTests.h"

#include "deskflow/Clipboard.h"
#include "deskflow/filetransfer/FileClipboardBridge.h"
#include "deskflow/filetransfer/FileOfferRegistry.h"

#include <QTemporaryDir>

#include <algorithm>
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
  // received files are not sent back: the caller keeps what the other computer already has
  QVERIFY(!toWire(local, wire, registry));
  QVERIFY(!has(wire, Format::Files));
  QVERIFY(!has(wire, Format::Text));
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

void FileClipboardBridgeTests::sameFilesAreRecognised()
{
  QTemporaryDir tmp;
  const fs::path dir = fs::path(tmp.path().toStdWString()) / "folder";
  fs::create_directories(dir);
  std::ofstream(dir / "a.txt") << "abc";
  std::ofstream(fs::path(tmp.path().toStdWString()) / "b.bin") << "12345";
  const std::vector<std::string> paths{pathToUtf8(dir), pathToUtf8(fs::path(tmp.path().toStdWString()) / "b.bin")};

  // the other computer offers the same names and sizes under its own id and order
  auto manifest = describeFiles(paths).value();
  manifest.id = "0123456789abcdef0123456789abcdef";
  std::reverse(manifest.entries.begin(), manifest.entries.end());

  Clipboard local;
  setLocalFiles(local, paths);
  QVERIFY(hasSameFiles(local, manifest));

  manifest.entries.front().size += 1;
  manifest.totalSize += 1;
  QVERIFY(!hasSameFiles(local, manifest));

  Clipboard text;
  fill(text, {{Format::Text, "hello"}});
  QVERIFY(!hasSameFiles(text, manifest));
}

QTEST_MAIN(FileClipboardBridgeTests)
