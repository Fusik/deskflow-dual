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

//! Copies local to wire; local file paths become a manifest.
//! Returns false, leaving wire untouched, when the clipboard only holds files received from the other
//! computer: sending it back would replace the source computer's clipboard with an empty one.
bool toWire(const IClipboard &local, IClipboard &wire, FileOfferRegistry &registry);

//! Copies wire to local without the Files format; returns the manifest when there is one
std::optional<FileManifest> fromWire(const IClipboard &wire, IClipboard &local);

//! Replaces local with just the given file paths
void setLocalFiles(IClipboard &local, const std::vector<std::string> &paths);

bool isIncomingPath(const std::string &utf8Path);

//! True when the local clipboard already holds files with the same names and sizes as the offer,
//! e.g. the user copied them here before or they were received earlier: nothing to download
bool hasSameFiles(const IClipboard &local, const FileManifest &manifest);

} // namespace deskflow::filetransfer
