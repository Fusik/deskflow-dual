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
