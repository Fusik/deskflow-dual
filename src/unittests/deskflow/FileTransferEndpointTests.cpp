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

void FileTransferEndpointTests::oversizedManifestIsRefused()
{
  QTemporaryDir dst;
  Pair pair(dst.path().toStdWString());
  bool requested = false;
  pair.receiver = std::make_unique<FileTransferEndpoint>(
      nullptr, nullptr, pair.receiverRegistry, [&requested](const std::string &) { requested = true; },
      [](ChunkType, const std::string &) {}, [&pair](const QString &note) { pair.notes << note; }
  );
  pair.receiver->setIncomingFolder(dst.path().toStdWString());

  // the sender claims the files are small enough, but they are not
  FileManifest m;
  m.id = "0123456789abcdef0123456789abcdef";
  m.tooLarge = false;
  m.totalSize = kMaxFileTransferBytes + 1;
  m.entries.push_back({"big.bin", m.totalSize, false});
  pair.receiver->startReceive(m, {});

  QVERIFY(!requested);
  QVERIFY(!pair.receiver->isReceiving());
  QVERIFY(pair.notes.last().startsWith("tooLarge|"));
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

void FileTransferEndpointTests::sameManifestDownloadsOnce()
{
  QTemporaryDir src;
  QTemporaryDir dst;
  const fs::path file = fs::path(src.path().toStdWString()) / "a.txt";
  std::ofstream(file, std::ios::binary) << "payload";
  Pair pair(dst.path().toStdWString());
  const auto manifest = pair.senderRegistry.createOffer({pathToUtf8(file)});

  int completions = 0;
  std::vector<std::string> firstPaths;
  std::vector<std::string> secondPaths;
  pair.receiver->startReceive(manifest, [&](const auto &paths) {
    ++completions;
    firstPaths = paths;
  });
  pair.pump();
  const auto notesAfterFirst = pair.notes.size();

  // the same clipboard arrives again (e.g. cursor came back): no second download, clipboard set again
  pair.receiver->startReceive(manifest, [&](const auto &paths) {
    ++completions;
    secondPaths = paths;
  });
  pair.pump();

  QCOMPARE(completions, 2);
  QCOMPARE(secondPaths, firstPaths);
  QCOMPARE(pair.notes.size(), notesAfterFirst); // no "started"/"done" notification for the repeat
}

void FileTransferEndpointTests::duplicateWhileReceivingCompletesBoth()
{
  // the server sends the same clipboard twice (clipboard and selection) before the download finishes
  QTemporaryDir src;
  QTemporaryDir dst;
  const fs::path file = fs::path(src.path().toStdWString()) / "big.bin";
  std::ofstream(file, std::ios::binary) << std::string(kFileChunkBytes * 3, 'z');
  Pair pair(dst.path().toStdWString());
  const auto manifest = pair.senderRegistry.createOffer({pathToUtf8(file)});

  int first = 0;
  int second = 0;
  pair.receiver->startReceive(manifest, [&](const auto &) { ++first; });
  QVERIFY(pair.receiver->isReceiving());
  pair.receiver->startReceive(manifest, [&](const auto &) { ++second; });
  pair.pump();

  QCOMPARE(first, 1);
  QCOMPARE(second, 1);
  QVERIFY(pair.notes.last().startsWith("done|"));
}

QTEST_MAIN(FileTransferEndpointTests)
