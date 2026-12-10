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
