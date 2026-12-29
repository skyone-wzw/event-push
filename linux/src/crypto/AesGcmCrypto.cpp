#include "crypto/AesGcmCrypto.h"

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <memory>

namespace EventPush {
namespace {

struct EvpCipherCtxDeleter {
    void operator()(EVP_CIPHER_CTX *ctx) const noexcept
    {
        EVP_CIPHER_CTX_free(ctx);
    }
};

using EvpCipherCtxPtr = std::unique_ptr<EVP_CIPHER_CTX, EvpCipherCtxDeleter>;

QByteArray decodeStrictBase64(const QString &input, bool *ok)
{
    const QByteArray trimmed = input.trimmed().toLatin1();
    if (trimmed.isEmpty()) {
        if (ok) {
            *ok = false;
        }
        return {};
    }
    const auto result = QByteArray::fromBase64Encoding(
        trimmed,
        QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    if (ok) {
        *ok = (result.decodingStatus == QByteArray::Base64DecodingStatus::Ok);
    }
    return result.decoded;
}

} // namespace

QString AesGcmCrypto::generateKeyBase64()
{
    QByteArray key(kKeyBytes, Qt::Uninitialized);
    if (RAND_bytes(reinterpret_cast<unsigned char *>(key.data()), kKeyBytes) != 1) {
        return {};
    }
    return QString::fromLatin1(key.toBase64());
}

CryptoResult AesGcmCrypto::decrypt(const QByteArray &wireBytes, const QString &keyBase64)
{
    return decryptBase64(QString::fromUtf8(wireBytes).trimmed(), keyBase64);
}

CryptoResult AesGcmCrypto::decryptBase64(const QString &encoded, const QString &keyBase64)
{
    bool keyOk = false;
    const QByteArray key = decodeStrictBase64(keyBase64, &keyOk);
    if (!keyOk || key.size() != kKeyBytes) {
        return CryptoResult::failure(QStringLiteral("Invalid key length: %1").arg(key.size()));
    }

    bool payloadOk = false;
    const QByteArray combined = decodeStrictBase64(encoded, &payloadOk);
    if (!payloadOk) {
        return CryptoResult::failure(QStringLiteral("Invalid Base64 ciphertext"));
    }
    if (combined.size() < kNonceBytes + kTagBytes) {
        return CryptoResult::failure(
            QStringLiteral("Ciphertext payload too short: %1").arg(combined.size()));
    }

    const unsigned char *iv = reinterpret_cast<const unsigned char *>(combined.constData());
    const int cipherLen = combined.size() - kNonceBytes - kTagBytes;
    const unsigned char *ciphertext = iv + kNonceBytes;
    const unsigned char *tag = ciphertext + cipherLen;

    EvpCipherCtxPtr ctx(EVP_CIPHER_CTX_new());
    if (!ctx) {
        return CryptoResult::failure(QStringLiteral("Failed to allocate OpenSSL cipher context"));
    }

    if (EVP_DecryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1) {
        return CryptoResult::failure(QStringLiteral("Failed to initialize AES-256-GCM"));
    }
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, kNonceBytes, nullptr) != 1) {
        return CryptoResult::failure(QStringLiteral("Failed to set GCM nonce length"));
    }
    if (EVP_DecryptInit_ex(ctx.get(),
                           nullptr,
                           nullptr,
                           reinterpret_cast<const unsigned char *>(key.constData()),
                           iv) != 1) {
        return CryptoResult::failure(QStringLiteral("Failed to set GCM key and nonce"));
    }

    QByteArray plaintext(cipherLen, Qt::Uninitialized);
    int outLen = 0;
    if (cipherLen > 0) {
        if (EVP_DecryptUpdate(ctx.get(),
                              reinterpret_cast<unsigned char *>(plaintext.data()),
                              &outLen,
                              ciphertext,
                              cipherLen) != 1) {
            return CryptoResult::failure(QStringLiteral("AES-GCM decryption failed"));
        }
    }
    int totalLen = outLen;

    if (EVP_CIPHER_CTX_ctrl(ctx.get(),
                            EVP_CTRL_GCM_SET_TAG,
                            kTagBytes,
                            const_cast<unsigned char *>(tag)) != 1) {
        return CryptoResult::failure(QStringLiteral("Failed to set GCM tag"));
    }

    int finalLen = 0;
    const int finalOk = EVP_DecryptFinal_ex(
        ctx.get(),
        reinterpret_cast<unsigned char *>(plaintext.data()) + totalLen,
        &finalLen);
    if (finalOk <= 0) {
        return CryptoResult::failure(QStringLiteral("AES-GCM authentication failed"));
    }

    totalLen += finalLen;
    plaintext.resize(totalLen);
    return CryptoResult::success(std::move(plaintext));
}

EncryptResult AesGcmCrypto::encryptBase64(const QByteArray &plaintext,
                                          const QString &keyBase64,
                                          const std::optional<QByteArray> &nonce)
{
    bool keyOk = false;
    const QByteArray key = decodeStrictBase64(keyBase64, &keyOk);
    if (!keyOk || key.size() != kKeyBytes) {
        return EncryptResult::failure(QStringLiteral("Invalid key length: %1").arg(key.size()));
    }

    QByteArray iv;
    if (nonce.has_value()) {
        iv = *nonce;
        if (iv.size() != kNonceBytes) {
            return EncryptResult::failure(QStringLiteral("Invalid nonce length: %1").arg(iv.size()));
        }
    } else {
        iv.resize(kNonceBytes);
        if (RAND_bytes(reinterpret_cast<unsigned char *>(iv.data()), kNonceBytes) != 1) {
            return EncryptResult::failure(QStringLiteral("Failed to generate random nonce"));
        }
    }

    EvpCipherCtxPtr ctx(EVP_CIPHER_CTX_new());
    if (!ctx) {
        return EncryptResult::failure(QStringLiteral("Failed to allocate OpenSSL cipher context"));
    }

    if (EVP_EncryptInit_ex(ctx.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1) {
        return EncryptResult::failure(QStringLiteral("Failed to initialize AES-256-GCM"));
    }
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, kNonceBytes, nullptr) != 1) {
        return EncryptResult::failure(QStringLiteral("Failed to set GCM nonce length"));
    }
    if (EVP_EncryptInit_ex(ctx.get(),
                           nullptr,
                           nullptr,
                           reinterpret_cast<const unsigned char *>(key.constData()),
                           reinterpret_cast<const unsigned char *>(iv.constData())) != 1) {
        return EncryptResult::failure(QStringLiteral("Failed to set GCM key and nonce"));
    }

    QByteArray ciphertext(plaintext.size(), Qt::Uninitialized);
    int outLen = 0;
    if (!plaintext.isEmpty()) {
        if (EVP_EncryptUpdate(ctx.get(),
                              reinterpret_cast<unsigned char *>(ciphertext.data()),
                              &outLen,
                              reinterpret_cast<const unsigned char *>(plaintext.constData()),
                              plaintext.size()) != 1) {
            return EncryptResult::failure(QStringLiteral("AES-GCM encryption failed"));
        }
    }
    int totalLen = outLen;

    int finalLen = 0;
    if (EVP_EncryptFinal_ex(ctx.get(),
                            reinterpret_cast<unsigned char *>(ciphertext.data()) + totalLen,
                            &finalLen) != 1) {
        return EncryptResult::failure(QStringLiteral("AES-GCM finalize failed"));
    }
    totalLen += finalLen;
    ciphertext.resize(totalLen);

    QByteArray tag(kTagBytes, Qt::Uninitialized);
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, kTagBytes, tag.data()) != 1) {
        return EncryptResult::failure(QStringLiteral("Failed to read GCM tag"));
    }

    QByteArray combined;
    combined.reserve(kNonceBytes + ciphertext.size() + kTagBytes);
    combined.append(iv);
    combined.append(ciphertext);
    combined.append(tag);
    return EncryptResult::success(QString::fromLatin1(combined.toBase64()));
}

} // namespace EventPush
