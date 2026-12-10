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
