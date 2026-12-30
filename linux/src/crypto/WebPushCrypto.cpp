// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "crypto/WebPushCrypto.h"

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/param_build.h>
#include <openssl/rand.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>

namespace EventPush {
namespace {

struct EvpPkeyDeleter {
    void operator()(EVP_PKEY *p) const noexcept { EVP_PKEY_free(p); }
};
struct EvpPkeyCtxDeleter {
    void operator()(EVP_PKEY_CTX *p) const noexcept { EVP_PKEY_CTX_free(p); }
};
struct EvpCipherCtxDeleter {
    void operator()(EVP_CIPHER_CTX *p) const noexcept { EVP_CIPHER_CTX_free(p); }
};
struct EvpKdfDeleter {
    void operator()(EVP_KDF *p) const noexcept { EVP_KDF_free(p); }
};
struct EvpKdfCtxDeleter {
    void operator()(EVP_KDF_CTX *p) const noexcept { EVP_KDF_CTX_free(p); }
};
struct OsslParamBldDeleter {
    void operator()(OSSL_PARAM_BLD *p) const noexcept { OSSL_PARAM_BLD_free(p); }
};
struct OsslParamDeleter {
    void operator()(OSSL_PARAM *p) const noexcept { OSSL_PARAM_free(p); }
};
struct BignumDeleter {
    void operator()(BIGNUM *p) const noexcept { BN_clear_free(p); }
};

using EvpPkeyPtr = std::unique_ptr<EVP_PKEY, EvpPkeyDeleter>;
using EvpPkeyCtxPtr = std::unique_ptr<EVP_PKEY_CTX, EvpPkeyCtxDeleter>;
using EvpCipherCtxPtr = std::unique_ptr<EVP_CIPHER_CTX, EvpCipherCtxDeleter>;
using EvpKdfPtr = std::unique_ptr<EVP_KDF, EvpKdfDeleter>;
using EvpKdfCtxPtr = std::unique_ptr<EVP_KDF_CTX, EvpKdfCtxDeleter>;
using OsslParamBldPtr = std::unique_ptr<OSSL_PARAM_BLD, OsslParamBldDeleter>;
using OsslParamPtr = std::unique_ptr<OSSL_PARAM, OsslParamDeleter>;
using BignumPtr = std::unique_ptr<BIGNUM, BignumDeleter>;

template <typename T>
struct ByteArrayCleanseGuard {
    T &buf;
    ~ByteArrayCleanseGuard() noexcept
    {
        if (!buf.isEmpty()) {
            OPENSSL_cleanse(buf.data(), static_cast<size_t>(buf.size()));
        }
    }
};

template <size_t N>
struct ArrayCleanseGuard {
    std::array<unsigned char, N> &buf;
    ~ArrayCleanseGuard() noexcept { OPENSSL_cleanse(buf.data(), buf.size()); }
};

constexpr unsigned char kWebPushInfoPrefix[] = "WebPush: info"; // includes trailing NUL (14 bytes)
constexpr unsigned char kCekInfo[] = "Content-Encoding: aes128gcm"; // includes trailing NUL (28 bytes)
constexpr unsigned char kNonceInfo[] = "Content-Encoding: nonce"; // includes trailing NUL (24 bytes)

QByteArray encodeBase64UrlUnpadded(const unsigned char *data, qsizetype len)
{
    return QByteArray(reinterpret_cast<const char *>(data), len)
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

QByteArray decodeStrictBase64UrlUnpadded(const QString &input, bool *ok)
{
    const QByteArray trimmed = input.trimmed().toLatin1();
    if (trimmed.isEmpty() || trimmed.contains('=')) {
        if (ok) {
            *ok = false;
        }
        return {};
    }
    const auto result = QByteArray::fromBase64Encoding(
        trimmed,
        QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
    if (ok) {
        *ok = (result.decodingStatus == QByteArray::Base64DecodingStatus::Ok);
    }
    return result.decoded;
}

uint32_t readBe32(const unsigned char *p)
{
    return (static_cast<uint32_t>(p[0]) << 24)
        | (static_cast<uint32_t>(p[1]) << 16)
        | (static_cast<uint32_t>(p[2]) << 8)
        | static_cast<uint32_t>(p[3]);
}

void writeBe32(unsigned char *p, uint32_t val)
{
    p[0] = static_cast<unsigned char>((val >> 24) & 0xFF);
    p[1] = static_cast<unsigned char>((val >> 16) & 0xFF);
    p[2] = static_cast<unsigned char>((val >> 8) & 0xFF);
    p[3] = static_cast<unsigned char>(val & 0xFF);
}

EvpPkeyPtr loadP256PublicKey(const unsigned char *pubBytes, size_t pubLen)
{
    if (pubLen != WebPushCrypto::kPublicKeyBytes || pubBytes[0] != 0x04) {
        return nullptr;
    }

    OsslParamBldPtr bld(OSSL_PARAM_BLD_new());
    if (!bld) {
        return nullptr;
    }
    if (OSSL_PARAM_BLD_push_utf8_string(bld.get(), OSSL_PKEY_PARAM_GROUP_NAME, "prime256v1", 0) != 1
        || OSSL_PARAM_BLD_push_octet_string(bld.get(), OSSL_PKEY_PARAM_PUB_KEY, pubBytes, pubLen) != 1) {
        return nullptr;
    }
    OsslParamPtr params(OSSL_PARAM_BLD_to_param(bld.get()));
    if (!params) {
        return nullptr;
    }

    EvpPkeyCtxPtr ctx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
    if (!ctx || EVP_PKEY_fromdata_init(ctx.get()) <= 0) {
        return nullptr;
    }
    EVP_PKEY *rawKey = nullptr;
    if (EVP_PKEY_fromdata(ctx.get(), &rawKey, EVP_PKEY_PUBLIC_KEY, params.get()) <= 0) {
        return nullptr;
    }
    EvpPkeyPtr key(rawKey);

    EvpPkeyCtxPtr checkCtx(EVP_PKEY_CTX_new_from_pkey(nullptr, key.get(), nullptr));
    if (!checkCtx || EVP_PKEY_public_check(checkCtx.get()) != 1) {
        return nullptr;
    }
    return key;
}

EvpPkeyPtr loadP256KeyPair(const unsigned char *pubBytes,
                            size_t pubLen,
                            const unsigned char *privBytes,
                            size_t privLen)
{
    if (pubLen != WebPushCrypto::kPublicKeyBytes
        || pubBytes[0] != 0x04
        || privLen != WebPushCrypto::kPrivateKeyBytes) {
        return nullptr;
    }

    BignumPtr privBn(BN_bin2bn(privBytes, static_cast<int>(privLen), nullptr));
    if (!privBn) {
        return nullptr;
    }

    OsslParamBldPtr bld(OSSL_PARAM_BLD_new());
    if (!bld) {
        return nullptr;
    }
    if (OSSL_PARAM_BLD_push_utf8_string(bld.get(), OSSL_PKEY_PARAM_GROUP_NAME, "prime256v1", 0) != 1
        || OSSL_PARAM_BLD_push_octet_string(bld.get(), OSSL_PKEY_PARAM_PUB_KEY, pubBytes, pubLen) != 1
        || OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_PRIV_KEY, privBn.get()) != 1) {
        return nullptr;
    }
    OsslParamPtr params(OSSL_PARAM_BLD_to_param(bld.get()));
    if (!params) {
        return nullptr;
    }

    EvpPkeyCtxPtr ctx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
    if (!ctx || EVP_PKEY_fromdata_init(ctx.get()) <= 0) {
        return nullptr;
    }
    EVP_PKEY *rawKey = nullptr;
    if (EVP_PKEY_fromdata(ctx.get(), &rawKey, EVP_PKEY_KEYPAIR, params.get()) <= 0) {
        return nullptr;
    }
    EvpPkeyPtr key(rawKey);

    EvpPkeyCtxPtr checkCtx(EVP_PKEY_CTX_new_from_pkey(nullptr, key.get(), nullptr));
    if (!checkCtx || EVP_PKEY_check(checkCtx.get()) != 1) {
        return nullptr;
    }
    return key;
}

bool deriveEcdhSecret(EVP_PKEY *localKey, EVP_PKEY *peerKey, std::array<unsigned char, 32> &out)
{
    EvpPkeyCtxPtr ctx(EVP_PKEY_CTX_new_from_pkey(nullptr, localKey, nullptr));
    if (!ctx) {
        return false;
    }
    if (EVP_PKEY_derive_init(ctx.get()) <= 0
        || EVP_PKEY_derive_set_peer(ctx.get(), peerKey) <= 0) {
        return false;
    }
    size_t secretLen = out.size();
    if (EVP_PKEY_derive(ctx.get(), out.data(), &secretLen) <= 0 || secretLen != out.size()) {
        return false;
    }
    return true;
}

bool hkdfSha256(const unsigned char *salt,
                size_t saltLen,
                const unsigned char *ikm,
                size_t ikmLen,
                const unsigned char *info,
                size_t infoLen,
                unsigned char *out,
                size_t outLen)
{
    EvpKdfPtr kdf(EVP_KDF_fetch(nullptr, "HKDF", nullptr));
    if (!kdf) {
        return false;
    }
    EvpKdfCtxPtr kctx(EVP_KDF_CTX_new(kdf.get()));
    if (!kctx) {
        return false;
    }

    char digest[] = "SHA256";
    OSSL_PARAM params[5];
    params[0] = OSSL_PARAM_construct_utf8_string(OSSL_KDF_PARAM_DIGEST, digest, 0);
    params[1] = OSSL_PARAM_construct_octet_string(
        OSSL_KDF_PARAM_KEY, const_cast<unsigned char *>(ikm), ikmLen);
    params[2] = OSSL_PARAM_construct_octet_string(
        OSSL_KDF_PARAM_SALT, const_cast<unsigned char *>(salt), saltLen);
    params[3] = OSSL_PARAM_construct_octet_string(
        OSSL_KDF_PARAM_INFO, const_cast<unsigned char *>(info), infoLen);
    params[4] = OSSL_PARAM_construct_end();

    return EVP_KDF_derive(kctx.get(), out, outLen, params) == 1;
}

bool deriveWebPushKeys(const unsigned char *auth,
                       const unsigned char *sharedSecret,
                       const unsigned char *uaPub,
                       const unsigned char *asPub,
                       const unsigned char *salt,
                       std::array<unsigned char, WebPushCrypto::kCekBytes> &cekOut,
                       std::array<unsigned char, WebPushCrypto::kNonceBytes> &baseNonceOut)
{
    std::array<unsigned char, sizeof(kWebPushInfoPrefix) + WebPushCrypto::kPublicKeyBytes * 2> keyInfo{};
    std::copy_n(kWebPushInfoPrefix, sizeof(kWebPushInfoPrefix), keyInfo.data());
    std::copy_n(uaPub, WebPushCrypto::kPublicKeyBytes, keyInfo.data() + sizeof(kWebPushInfoPrefix));
    std::copy_n(asPub,
                WebPushCrypto::kPublicKeyBytes,
                keyInfo.data() + sizeof(kWebPushInfoPrefix) + WebPushCrypto::kPublicKeyBytes);

    std::array<unsigned char, 32> ikm{};
    ArrayCleanseGuard<32> ikmGuard{ikm};
    if (!hkdfSha256(auth,
                    WebPushCrypto::kAuthSecretBytes,
                    sharedSecret,
                    32,
                    keyInfo.data(),
                    keyInfo.size(),
                    ikm.data(),
                    ikm.size())) {
        return false;
    }

    if (!hkdfSha256(salt,
                    WebPushCrypto::kSaltBytes,
                    ikm.data(),
                    ikm.size(),
                    kCekInfo,
                    sizeof(kCekInfo),
                    cekOut.data(),
                    cekOut.size())) {
        return false;
    }

    if (!hkdfSha256(salt,
                    WebPushCrypto::kSaltBytes,
                    ikm.data(),
                    ikm.size(),
                    kNonceInfo,
                    sizeof(kNonceInfo),
                    baseNonceOut.data(),
                    baseNonceOut.size())) {
        return false;
    }

    return true;
}

void computeRecordNonce(const std::array<unsigned char, WebPushCrypto::kNonceBytes> &baseNonce,
                        uint64_t seq,
                        std::array<unsigned char, WebPushCrypto::kNonceBytes> &out)
{
    out = baseNonce;
    for (int i = 0; i < 8; ++i) {
        out[WebPushCrypto::kNonceBytes - 1 - i] ^=
            static_cast<unsigned char>((seq >> (i * 8)) & 0xFF);
    }
}

bool extractKeyPairBytes(EVP_PKEY *pkey,
                         std::array<unsigned char, WebPushCrypto::kPublicKeyBytes> &pubOut,
                         std::array<unsigned char, WebPushCrypto::kPrivateKeyBytes> &privOut)
{
    size_t pubLen = pubOut.size();
    if (EVP_PKEY_get_octet_string_param(
            pkey, OSSL_PKEY_PARAM_PUB_KEY, pubOut.data(), pubOut.size(), &pubLen) != 1
        || pubLen != pubOut.size()
        || pubOut[0] != 0x04) {
        return false;
    }

    BIGNUM *rawBn = nullptr;
    if (EVP_PKEY_get_bn_param(pkey, OSSL_PKEY_PARAM_PRIV_KEY, &rawBn) != 1) {
        return false;
    }
    BignumPtr privBn(rawBn);
    return BN_bn2binpad(privBn.get(), privOut.data(), static_cast<int>(privOut.size()))
        == static_cast<int>(privOut.size());
}

} // namespace

std::optional<WebPushKeySet> WebPushCrypto::generateKeySet()
{
    EvpPkeyPtr keypair(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "prime256v1"));
    if (!keypair) {
        return std::nullopt;
    }

    std::array<unsigned char, kPublicKeyBytes> pub{};
    std::array<unsigned char, kPrivateKeyBytes> priv{};
    std::array<unsigned char, kAuthSecretBytes> auth{};
    ArrayCleanseGuard<kPrivateKeyBytes> privGuard{priv};
    ArrayCleanseGuard<kAuthSecretBytes> authGuard{auth};

    if (!extractKeyPairBytes(keypair.get(), pub, priv)) {
        return std::nullopt;
    }
    if (RAND_bytes(auth.data(), kAuthSecretBytes) != 1) {
        return std::nullopt;
    }

    WebPushKeySet result;
    result.publicKeyB64Url = QString::fromLatin1(encodeBase64UrlUnpadded(pub.data(), kPublicKeyBytes));
    result.privateKeyB64Url = QString::fromLatin1(encodeBase64UrlUnpadded(priv.data(), kPrivateKeyBytes));
    result.authSecretB64Url = QString::fromLatin1(encodeBase64UrlUnpadded(auth.data(), kAuthSecretBytes));
    return result;
}

CryptoResult WebPushCrypto::decrypt(const QByteArray &ciphertext, const WebPushKeySet &keys)
{
    bool pubOk = false;
    bool privOk = false;
    bool authOk = false;
    const QByteArray uaPub = decodeStrictBase64UrlUnpadded(keys.publicKeyB64Url, &pubOk);
    QByteArray uaPriv = decodeStrictBase64UrlUnpadded(keys.privateKeyB64Url, &privOk);
    QByteArray auth = decodeStrictBase64UrlUnpadded(keys.authSecretB64Url, &authOk);
    ByteArrayCleanseGuard<QByteArray> privGuard{uaPriv};
    ByteArrayCleanseGuard<QByteArray> authGuard{auth};

    if (!pubOk || uaPub.size() != kPublicKeyBytes
        || static_cast<unsigned char>(uaPub[0]) != 0x04) {
        return CryptoResult::failure(QStringLiteral("Invalid recipient public key"));
    }
    if (!privOk || uaPriv.size() != kPrivateKeyBytes) {
        return CryptoResult::failure(QStringLiteral("Invalid recipient private key"));
    }
    if (!authOk || auth.size() != kAuthSecretBytes) {
        return CryptoResult::failure(QStringLiteral("Invalid auth secret"));
    }

    if (ciphertext.size() < kHeaderBytes + 1 + kTagBytes) {
        return CryptoResult::failure(
            QStringLiteral("Ciphertext payload too short: %1").arg(ciphertext.size()));
    }

    const unsigned char *raw = reinterpret_cast<const unsigned char *>(ciphertext.constData());
    const unsigned char *salt = raw;
    const uint32_t recordSize = readBe32(raw + kSaltBytes);
    if (recordSize < kMinRecordSize || recordSize > kMaxRecordSize) {
        return CryptoResult::failure(QStringLiteral("Invalid record size: %1").arg(recordSize));
    }

    const uint8_t idlen = raw[kSaltBytes + 4];
    if (idlen != kPublicKeyBytes) {
        return CryptoResult::failure(QStringLiteral("Invalid sender public key length: %1").arg(idlen));
    }

    const unsigned char *asPub = raw + kSaltBytes + 4 + 1;
    if (asPub[0] != 0x04) {
        return CryptoResult::failure(QStringLiteral("Sender public key is not uncompressed"));
    }

    EvpPkeyPtr uaKeypair = loadP256KeyPair(
        reinterpret_cast<const unsigned char *>(uaPub.constData()),
        static_cast<size_t>(uaPub.size()),
        reinterpret_cast<const unsigned char *>(uaPriv.constData()),
        static_cast<size_t>(uaPriv.size()));
    if (!uaKeypair) {
        return CryptoResult::failure(QStringLiteral("Failed to load recipient P-256 keypair"));
    }

    EvpPkeyPtr asPeerKey = loadP256PublicKey(asPub, kPublicKeyBytes);
    if (!asPeerKey) {
        return CryptoResult::failure(QStringLiteral("Invalid sender P-256 public key"));
    }

    std::array<unsigned char, 32> sharedSecret{};
    ArrayCleanseGuard<32> sharedGuard{sharedSecret};
    if (!deriveEcdhSecret(uaKeypair.get(), asPeerKey.get(), sharedSecret)) {
        return CryptoResult::failure(QStringLiteral("ECDH key agreement failed"));
    }

    std::array<unsigned char, kCekBytes> cek{};
    std::array<unsigned char, kNonceBytes> baseNonce{};
    ArrayCleanseGuard<kCekBytes> cekGuard{cek};
    ArrayCleanseGuard<kNonceBytes> nonceGuard{baseNonce};
    if (!deriveWebPushKeys(reinterpret_cast<const unsigned char *>(auth.constData()),
                           sharedSecret.data(),
                           reinterpret_cast<const unsigned char *>(uaPub.constData()),
                           asPub,
                           salt,
                           cek,
                           baseNonce)) {
        return CryptoResult::failure(QStringLiteral("HKDF key derivation failed"));
    }

    QByteArray output;
    output.reserve(ciphertext.size() - kHeaderBytes);

    qsizetype offset = kHeaderBytes;
    uint64_t seq = 0;
    while (offset < ciphertext.size()) {
        const qsizetype remaining = ciphertext.size() - offset;
        const qsizetype chunkLen = std::min<qsizetype>(static_cast<qsizetype>(recordSize), remaining);
        const bool isLast = (offset + chunkLen == ciphertext.size());
        if (chunkLen < 1 + kTagBytes) {
            return CryptoResult::failure(QStringLiteral("Encrypted record too short"));
        }

        const int encLen = static_cast<int>(chunkLen - kTagBytes);
        const unsigned char *encData = raw + offset;
        const unsigned char *tag = encData + encLen;

        std::array<unsigned char, kNonceBytes> recordNonce{};
        computeRecordNonce(baseNonce, seq, recordNonce);

        EvpCipherCtxPtr ctx(EVP_CIPHER_CTX_new());
        if (!ctx) {
            return CryptoResult::failure(QStringLiteral("Failed to allocate cipher context"));
        }
        if (EVP_DecryptInit_ex(ctx.get(), EVP_aes_128_gcm(), nullptr, nullptr, nullptr) != 1
            || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, kNonceBytes, nullptr) != 1
            || EVP_DecryptInit_ex(ctx.get(), nullptr, nullptr, cek.data(), recordNonce.data()) != 1) {
            return CryptoResult::failure(QStringLiteral("Failed to initialize AES-128-GCM"));
        }

        QByteArray recordPlain(encLen, Qt::Uninitialized);
        int outLen = 0;
        if (EVP_DecryptUpdate(ctx.get(),
                              reinterpret_cast<unsigned char *>(recordPlain.data()),
                              &outLen,
                              encData,
                              encLen) != 1) {
            return CryptoResult::failure(QStringLiteral("AES-128-GCM decryption failed"));
        }
        int totalLen = outLen;

        if (EVP_CIPHER_CTX_ctrl(ctx.get(),
                                EVP_CTRL_GCM_SET_TAG,
                                kTagBytes,
                                const_cast<unsigned char *>(tag)) != 1) {
            return CryptoResult::failure(QStringLiteral("Failed to set GCM tag"));
        }

        int finalLen = 0;
        if (EVP_DecryptFinal_ex(ctx.get(),
                                reinterpret_cast<unsigned char *>(recordPlain.data()) + totalLen,
                                &finalLen) <= 0) {
            return CryptoResult::failure(QStringLiteral("AES-128-GCM authentication failed"));
        }
        totalLen += finalLen;
        recordPlain.resize(totalLen);

        // Strip RFC 8188 zero padding and validate delimiter byte (0x02 final, 0x01 non-final).
        qsizetype padIdx = recordPlain.size() - 1;
        while (padIdx >= 0 && recordPlain[padIdx] == '\0') {
            --padIdx;
        }
        if (padIdx < 0) {
            return CryptoResult::failure(QStringLiteral("Missing RFC 8188 padding delimiter"));
        }
        const unsigned char expectedDelimiter = isLast ? 0x02 : 0x01;
        if (static_cast<unsigned char>(recordPlain[padIdx]) != expectedDelimiter) {
            return CryptoResult::failure(QStringLiteral("Invalid RFC 8188 padding delimiter"));
        }

        output.append(recordPlain.constData(), padIdx);
        offset += chunkLen;
        ++seq;
    }

    return CryptoResult::success(std::move(output));
}

CryptoResult WebPushCrypto::encrypt(const QByteArray &plaintext,
                                    const QString &recipientPublicKeyB64Url,
                                    const QString &authSecretB64Url)
{
    if (plaintext.isEmpty()) {
        return CryptoResult::failure(QStringLiteral("Plaintext must not be empty"));
    }

    bool pubOk = false;
    bool authOk = false;
    const QByteArray uaPub = decodeStrictBase64UrlUnpadded(recipientPublicKeyB64Url, &pubOk);
    QByteArray auth = decodeStrictBase64UrlUnpadded(authSecretB64Url, &authOk);
    ByteArrayCleanseGuard<QByteArray> authGuard{auth};

    if (!pubOk || uaPub.size() != kPublicKeyBytes
        || static_cast<unsigned char>(uaPub[0]) != 0x04) {
        return CryptoResult::failure(QStringLiteral("Invalid recipient public key"));
    }
    if (!authOk || auth.size() != kAuthSecretBytes) {
        return CryptoResult::failure(QStringLiteral("Invalid auth secret"));
    }

    EvpPkeyPtr uaKey = loadP256PublicKey(
        reinterpret_cast<const unsigned char *>(uaPub.constData()),
        static_cast<size_t>(uaPub.size()));
    if (!uaKey) {
        return CryptoResult::failure(QStringLiteral("Invalid recipient P-256 public key"));
    }

    EvpPkeyPtr asKeypair(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "prime256v1"));
    if (!asKeypair) {
        return CryptoResult::failure(QStringLiteral("Failed to generate ephemeral keypair"));
    }

    std::array<unsigned char, kPublicKeyBytes> asPub{};
    std::array<unsigned char, kPrivateKeyBytes> asPriv{};
    ArrayCleanseGuard<kPrivateKeyBytes> asPrivGuard{asPriv};
    if (!extractKeyPairBytes(asKeypair.get(), asPub, asPriv)) {
        return CryptoResult::failure(QStringLiteral("Failed to export ephemeral public key"));
    }

    std::array<unsigned char, kSaltBytes> salt{};
    if (RAND_bytes(salt.data(), kSaltBytes) != 1) {
        return CryptoResult::failure(QStringLiteral("Failed to generate random salt"));
    }

    std::array<unsigned char, 32> sharedSecret{};
    ArrayCleanseGuard<32> sharedGuard{sharedSecret};
    if (!deriveEcdhSecret(asKeypair.get(), uaKey.get(), sharedSecret)) {
        return CryptoResult::failure(QStringLiteral("ECDH key agreement failed"));
    }

    std::array<unsigned char, kCekBytes> cek{};
    std::array<unsigned char, kNonceBytes> nonce{};
    ArrayCleanseGuard<kCekBytes> cekGuard{cek};
    ArrayCleanseGuard<kNonceBytes> nonceGuard{nonce};
    if (!deriveWebPushKeys(reinterpret_cast<const unsigned char *>(auth.constData()),
                           sharedSecret.data(),
                           reinterpret_cast<const unsigned char *>(uaPub.constData()),
                           asPub.data(),
                           salt.data(),
                           cek,
                           nonce)) {
        return CryptoResult::failure(QStringLiteral("HKDF key derivation failed"));
    }

    const qsizetype recordPlainLen = plaintext.size() + 1;
    const uint32_t recordSize = static_cast<uint32_t>(recordPlainLen + kTagBytes);
    if (recordSize < kMinRecordSize || recordSize > kMaxRecordSize) {
        return CryptoResult::failure(QStringLiteral("Invalid record size: %1").arg(recordSize));
    }

    QByteArray padded;
    padded.reserve(recordPlainLen);
    padded.append(plaintext);
    padded.append('\x02');

    EvpCipherCtxPtr ctx(EVP_CIPHER_CTX_new());
    if (!ctx) {
        return CryptoResult::failure(QStringLiteral("Failed to allocate cipher context"));
    }
    if (EVP_EncryptInit_ex(ctx.get(), EVP_aes_128_gcm(), nullptr, nullptr, nullptr) != 1
        || EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_SET_IVLEN, kNonceBytes, nullptr) != 1
        || EVP_EncryptInit_ex(ctx.get(), nullptr, nullptr, cek.data(), nonce.data()) != 1) {
        return CryptoResult::failure(QStringLiteral("Failed to initialize AES-128-GCM"));
    }

    QByteArray enc(padded.size(), Qt::Uninitialized);
    int outLen = 0;
    if (EVP_EncryptUpdate(ctx.get(),
                          reinterpret_cast<unsigned char *>(enc.data()),
                          &outLen,
                          reinterpret_cast<const unsigned char *>(padded.constData()),
                          static_cast<int>(padded.size())) != 1) {
        return CryptoResult::failure(QStringLiteral("AES-128-GCM encryption failed"));
    }
    int totalLen = outLen;
    int finalLen = 0;
    if (EVP_EncryptFinal_ex(ctx.get(),
                            reinterpret_cast<unsigned char *>(enc.data()) + totalLen,
                            &finalLen) != 1) {
        return CryptoResult::failure(QStringLiteral("AES-128-GCM finalize failed"));
    }
    totalLen += finalLen;
    enc.resize(totalLen);

    std::array<unsigned char, kTagBytes> tag{};
    if (EVP_CIPHER_CTX_ctrl(ctx.get(), EVP_CTRL_GCM_GET_TAG, kTagBytes, tag.data()) != 1) {
        return CryptoResult::failure(QStringLiteral("Failed to get GCM tag"));
    }

    QByteArray output;
    output.reserve(kHeaderBytes + enc.size() + kTagBytes);
    output.append(reinterpret_cast<const char *>(salt.data()), kSaltBytes);
    unsigned char rsBytes[4]{};
    writeBe32(rsBytes, recordSize);
    output.append(reinterpret_cast<const char *>(rsBytes), 4);
    output.append(static_cast<char>(kPublicKeyBytes));
    output.append(reinterpret_cast<const char *>(asPub.data()), kPublicKeyBytes);
    output.append(enc);
    output.append(reinterpret_cast<const char *>(tag.data()), kTagBytes);
    return CryptoResult::success(std::move(output));
}

} // namespace EventPush
