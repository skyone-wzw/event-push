// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

#include <cstdint>
#include <optional>

namespace EventPush {

struct DeviceIdentityKeyPair {
    QString publicKeyB64Url;  // 65B uncompressed P-256, unpadded Base64URL
    QString privateKeyB64Url; // 32B big-endian scalar, unpadded Base64URL

    bool isValid() const
    {
        return !publicKeyB64Url.trimmed().isEmpty()
            && !privateKeyB64Url.trimmed().isEmpty();
    }
};

struct HttpSignatureHeaders {
    bool ok = false;
    QByteArray contentDigest;  // empty when no body
    QByteArray signatureInput;
    QByteArray signature;
    QByteArray signatureBase;
    QString error;
};

/**
 * ECDSA P-256 device identity keypair and RFC 9421 (`ecdsa-p256-sha256`) +
 * RFC 9530 (`Content-Digest`) HTTP request signer backed by OpenSSL.
 * Kept strictly separate from WebPushCrypto (push payload encryption).
 */
class DeviceIdentityCrypto
{
public:
    static constexpr int kPublicKeyBytes = 65;
    static constexpr int kPrivateKeyBytes = 32;
    static constexpr int kNonceBytes = 16;
    static constexpr int kRawSignatureBytes = 64;
    static constexpr auto kSignatureLabel = "sig1";
    static constexpr auto kSignatureAlg = "ecdsa-p256-sha256";
    static constexpr auto kPairingKeyId = "pairing";

    static std::optional<DeviceIdentityKeyPair> generateKeyPair();

    static QByteArray computeContentDigest(const QByteArray &body);
    static QString formatAuthority(const QUrl &url);
    static QString formatPath(const QUrl &url);

    static HttpSignatureHeaders signHttpRequest(
        const QString &method,
        const QUrl &url,
        const std::optional<QByteArray> &body,
        const DeviceIdentityKeyPair &keyPair,
        const QString &keyId,
        std::optional<uint64_t> createdOverride = std::nullopt,
        std::optional<QString> nonceOverride = std::nullopt);

    static bool verifyRawSignature(
        const QByteArray &signatureBase,
        const QByteArray &signatureHeaderValue,
        const QString &publicKeyB64Url);
};

} // namespace EventPush
