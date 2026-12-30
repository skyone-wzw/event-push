// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QByteArray>
#include <QString>
#include <QtTypes>

#include <cstdint>
#include <optional>

namespace EventPush {

enum class PayloadFormat : uint8_t {
    Json = 0x01,
    BrotliJson = 0x02,
};

constexpr qsizetype kMaxDecompressedJsonBytes = 128 * 1024;

std::optional<QByteArray> unwrapPayloadFrame(const QByteArray &framed, QString *errorOut = nullptr);

} // namespace EventPush
