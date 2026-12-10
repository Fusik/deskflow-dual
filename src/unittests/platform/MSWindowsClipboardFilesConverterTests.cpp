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
  const std::string paths = "C:\\dokumenty\\za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87.txt"; // zazolc with Polish letters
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
