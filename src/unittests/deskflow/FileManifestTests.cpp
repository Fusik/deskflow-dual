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
