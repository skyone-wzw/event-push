// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "events/PayloadFrame.h"

#include <brotli/decode.h>

#include <algorithm>
#include <array>
#include <memory>

namespace EventPush {
namespace {

struct BrotliDecoderDeleter {
    void operator()(BrotliDecoderState *state) const noexcept
    {
        if (state) {
            BrotliDecoderDestroyInstance(state);
        }
    }
};

using BrotliDecoderPtr = std::unique_ptr<BrotliDecoderState, BrotliDecoderDeleter>;

std::optional<QByteArray> decompressBrotli(const QByteArray &compressed, QString *errorOut)
{
    BrotliDecoderPtr state(BrotliDecoderCreateInstance(nullptr, nullptr, nullptr));
    if (!state) {
        if (errorOut) {
            *errorOut = QStringLiteral("Failed to create Brotli decoder");
        }
        return std::nullopt;
    }

    size_t availableIn = static_cast<size_t>(compressed.size());
    const uint8_t *nextIn = reinterpret_cast<const uint8_t *>(compressed.constData());

    QByteArray out;
    out.reserve(std::min<qsizetype>(compressed.size() * 4, kMaxDecompressedJsonBytes));

    std::array<uint8_t, 4096> chunk{};
    for (;;) {
        size_t availableOut = chunk.size();
        uint8_t *nextOut = chunk.data();
        const BrotliDecoderResult result = BrotliDecoderDecompressStream(
            state.get(),
            &availableIn,
            &nextIn,
            &availableOut,
            &nextOut,
            nullptr);

        const qsizetype produced = static_cast<qsizetype>(chunk.size() - availableOut);
        if (produced > 0) {
            if (out.size() + produced > kMaxDecompressedJsonBytes) {
                if (errorOut) {
                    *errorOut = QStringLiteral("Decompressed payload exceeds maximum allowed size");
                }
                return std::nullopt;
            }
            out.append(reinterpret_cast<const char *>(chunk.data()), produced);
        }

        if (result == BROTLI_DECODER_RESULT_SUCCESS) {
            if (availableIn != 0) {
                if (errorOut) {
                    *errorOut = QStringLiteral("Unexpected trailing bytes after Brotli stream");
                }
                return std::nullopt;
            }
            return out;
        }
        if (result == BROTLI_DECODER_RESULT_NEEDS_MORE_OUTPUT) {
            continue;
        }
        if (result == BROTLI_DECODER_RESULT_NEEDS_MORE_INPUT) {
            if (errorOut) {
                *errorOut = QStringLiteral("Truncated Brotli payload");
            }
            return std::nullopt;
        }
        if (errorOut) {
            *errorOut = QStringLiteral("Corrupted Brotli payload");
        }
        return std::nullopt;
    }
}

} // namespace

std::optional<QByteArray> unwrapPayloadFrame(const QByteArray &framed, QString *errorOut)
{
    if (framed.size() < 2) {
        if (errorOut) {
            *errorOut = QStringLiteral("Framed payload too short");
        }
        return std::nullopt;
    }

    const uint8_t formatByte = static_cast<uint8_t>(framed[0]);
    const QByteArray body = framed.mid(1);
    switch (formatByte) {
    case static_cast<uint8_t>(PayloadFormat::Json):
        if (body.size() > kMaxDecompressedJsonBytes) {
            if (errorOut) {
                *errorOut = QStringLiteral("Raw payload exceeds maximum allowed size");
            }
            return std::nullopt;
        }
        return body;
    case static_cast<uint8_t>(PayloadFormat::BrotliJson):
        return decompressBrotli(body, errorOut);
    default:
        if (errorOut) {
            *errorOut = QStringLiteral("Unsupported payload format: 0x%1")
                            .arg(formatByte, 2, 16, QLatin1Char('0'));
        }
        return std::nullopt;
    }
}

} // namespace EventPush
