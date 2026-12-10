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
