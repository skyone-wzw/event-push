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

struct EncryptResult {
    bool ok = false;
    QString encodedBase64;
    QString error;

    static EncryptResult success(QString b64)
    {
        return EncryptResult{true, std::move(b64), {}};
    }

    static EncryptResult failure(QString message)
    {
        return EncryptResult{false, {}, std::move(message)};
    }
};

/**
 * AES-256-GCM helper compatible with server/src/crypto.rs and Android AesGcmCrypto.kt.
 * Wire format: Standard Base64 of `Nonce (12B) || Ciphertext || Tag (16B)` without AAD.
 */
class AesGcmCrypto
{
public:
    static constexpr int kKeyBytes = 32;
    static constexpr int kNonceBytes = 12;
    static constexpr int kTagBytes = 16;

    static QString generateKeyBase64();

    static CryptoResult decrypt(const QByteArray &wireBytes, const QString &keyBase64);
    static CryptoResult decryptBase64(const QString &encoded, const QString &keyBase64);

    static EncryptResult encryptBase64(const QByteArray &plaintext,
                                       const QString &keyBase64,
                                       const std::optional<QByteArray> &nonce = std::nullopt);
};

} // namespace EventPush
