// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace EventPush {

struct CryptoResult {
    bool ok = false;
    QByteArray data;
    QString error;

    static CryptoResult success(QByteArray bytes)
    {
        return CryptoResult{true, std::move(bytes), {}};
    }

    static CryptoResult failure(QString message)
    {
        return CryptoResult{false, {}, std::move(message)};
    }
};

struct WebPushKeySet {
    QString publicKeyB64Url;  // 65B uncompressed P-256, unpadded Base64URL
    QString privateKeyB64Url; // 32B big-endian scalar, unpadded Base64URL
    QString authSecretB64Url; // 16B random secret, unpadded Base64URL

    bool isValid() const
    {
        return !publicKeyB64Url.trimmed().isEmpty()
            && !privateKeyB64Url.trimmed().isEmpty()
            && !authSecretB64Url.trimmed().isEmpty();
    }
};

/**
 * RFC 8291 / RFC 8188 (`aes128gcm`) Web Push Message Encryption helper backed by OpenSSL.
 * Operates exclusively on opaque byte arrays and is decoupled from payload parsing.
 */
class WebPushCrypto
{
public:
    static constexpr int kPublicKeyBytes = 65;
    static constexpr int kPrivateKeyBytes = 32;
    static constexpr int kAuthSecretBytes = 16;
    static constexpr int kSaltBytes = 16;
    static constexpr int kNonceBytes = 12;
    static constexpr int kCekBytes = 16;
    static constexpr int kTagBytes = 16;
    static constexpr int kMinRecordSize = 18;
    static constexpr int kHeaderBytes = kSaltBytes + 4 + 1 + kPublicKeyBytes; // 86
    static constexpr int kMaxRecordSize = 1024 * 1024;

    static std::optional<WebPushKeySet> generateKeySet();

    static CryptoResult decrypt(const QByteArray &ciphertext, const WebPushKeySet &keys);

    static CryptoResult encrypt(const QByteArray &plaintext,
                                const QString &recipientPublicKeyB64Url,
                                const QString &authSecretB64Url);
};

} // namespace EventPush
