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
