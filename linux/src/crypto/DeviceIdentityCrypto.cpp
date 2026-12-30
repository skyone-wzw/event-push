// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "crypto/DeviceIdentityCrypto.h"

#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/crypto.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>
#include <openssl/rand.h>

#include <QDateTime>

#include <array>
#include <memory>

namespace EventPush {
namespace {

struct EvpPkeyDeleter {
    void operator()(EVP_PKEY *p) const noexcept { EVP_PKEY_free(p); }
};
struct EvpPkeyCtxDeleter {
    void operator()(EVP_PKEY_CTX *p) const noexcept { EVP_PKEY_CTX_free(p); }
};
struct EvpMdCtxDeleter {
    void operator()(EVP_MD_CTX *p) const noexcept { EVP_MD_CTX_free(p); }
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
struct EcdsaSigDeleter {
    void operator()(ECDSA_SIG *p) const noexcept { ECDSA_SIG_free(p); }
};

using EvpPkeyPtr = std::unique_ptr<EVP_PKEY, EvpPkeyDeleter>;
using EvpPkeyCtxPtr = std::unique_ptr<EVP_PKEY_CTX, EvpPkeyCtxDeleter>;
using EvpMdCtxPtr = std::unique_ptr<EVP_MD_CTX, EvpMdCtxDeleter>;
using OsslParamBldPtr = std::unique_ptr<OSSL_PARAM_BLD, OsslParamBldDeleter>;
using OsslParamPtr = std::unique_ptr<OSSL_PARAM, OsslParamDeleter>;
using BignumPtr = std::unique_ptr<BIGNUM, BignumDeleter>;
using EcdsaSigPtr = std::unique_ptr<ECDSA_SIG, EcdsaSigDeleter>;

template <size_t N>
struct ArrayCleanseGuard {
    std::array<unsigned char, N> &buf;
    ~ArrayCleanseGuard() noexcept { OPENSSL_cleanse(buf.data(), buf.size()); }
};

struct ByteArrayCleanseGuard {
    QByteArray &buf;
    ~ByteArrayCleanseGuard() noexcept
    {
        if (!buf.isEmpty()) {
            OPENSSL_cleanse(buf.data(), static_cast<size_t>(buf.size()));
        }
    }
};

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

EvpPkeyPtr loadP256KeyPair(const unsigned char *pubBytes,
                            size_t pubLen,
                            const unsigned char *privBytes,
                            size_t privLen)
{
    if (pubLen != DeviceIdentityCrypto::kPublicKeyBytes
        || pubBytes[0] != 0x04
        || privLen != DeviceIdentityCrypto::kPrivateKeyBytes) {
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

EvpPkeyPtr loadP256PublicKey(const unsigned char *pubBytes, size_t pubLen)
{
    if (pubLen != DeviceIdentityCrypto::kPublicKeyBytes || pubBytes[0] != 0x04) {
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

bool derToP1363(const unsigned char *der, size_t derLen, std::array<unsigned char, 64> &out)
{
    const unsigned char *cursor = der;
    EcdsaSigPtr sig(d2i_ECDSA_SIG(nullptr, &cursor, static_cast<long>(derLen)));
    if (!sig || cursor != der + derLen) {
        return false;
    }
    const BIGNUM *r = nullptr;
    const BIGNUM *s = nullptr;
    ECDSA_SIG_get0(sig.get(), &r, &s);
    if (!r || !s) {
        return false;
    }
    return BN_bn2binpad(r, out.data(), 32) == 32
        && BN_bn2binpad(s, out.data() + 32, 32) == 32;
}

} // namespace

std::optional<DeviceIdentityKeyPair> DeviceIdentityCrypto::generateKeyPair()
{
    EvpPkeyPtr keypair(EVP_PKEY_Q_keygen(nullptr, nullptr, "EC", "prime256v1"));
    if (!keypair) {
        return std::nullopt;
    }

    std::array<unsigned char, kPublicKeyBytes> pub{};
    std::array<unsigned char, kPrivateKeyBytes> priv{};
    ArrayCleanseGuard<kPrivateKeyBytes> privGuard{priv};

    size_t pubLen = pub.size();
    if (EVP_PKEY_get_octet_string_param(
            keypair.get(), OSSL_PKEY_PARAM_PUB_KEY, pub.data(), pub.size(), &pubLen) != 1
        || pubLen != pub.size()
        || pub[0] != 0x04) {
        return std::nullopt;
    }

    BIGNUM *rawBn = nullptr;
    if (EVP_PKEY_get_bn_param(keypair.get(), OSSL_PKEY_PARAM_PRIV_KEY, &rawBn) != 1) {
        return std::nullopt;
    }
    BignumPtr privBn(rawBn);
    if (BN_bn2binpad(privBn.get(), priv.data(), kPrivateKeyBytes) != kPrivateKeyBytes) {
        return std::nullopt;
    }

    DeviceIdentityKeyPair result;
    result.publicKeyB64Url = QString::fromLatin1(encodeBase64UrlUnpadded(pub.data(), kPublicKeyBytes));
    result.privateKeyB64Url = QString::fromLatin1(encodeBase64UrlUnpadded(priv.data(), kPrivateKeyBytes));
    return result;
}

QByteArray DeviceIdentityCrypto::computeContentDigest(const QByteArray &body)
{
    unsigned char hash[EVP_MAX_MD_SIZE]{};
    unsigned int hashLen = 0;
    EVP_Digest(body.constData(), static_cast<size_t>(body.size()), hash, &hashLen, EVP_sha256(), nullptr);
    const QByteArray b64 = QByteArray(reinterpret_cast<const char *>(hash), static_cast<qsizetype>(hashLen)).toBase64();
    return QByteArrayLiteral("sha-256=:") + b64 + QByteArrayLiteral(":");
}

QString DeviceIdentityCrypto::formatAuthority(const QUrl &url)
{
    QString host = url.host(QUrl::FullyEncoded).toLower();
    if (host.contains(QLatin1Char(':')) && !host.startsWith(QLatin1Char('['))) {
        host = QStringLiteral("[%1]").arg(host);
    }
    const QString scheme = url.scheme().toLower();
    const int port = url.port();
    const int defaultPort = (scheme == QStringLiteral("http")) ? 80
                          : (scheme == QStringLiteral("https")) ? 443
                                                                : -1;
    if (port > 0 && port != defaultPort) {
        return QStringLiteral("%1:%2").arg(host).arg(port);
    }
    return host;
}

QString DeviceIdentityCrypto::formatPath(const QUrl &url)
{
    const QString path = url.path(QUrl::FullyEncoded);
    return path.isEmpty() ? QStringLiteral("/") : path;
}

HttpSignatureHeaders DeviceIdentityCrypto::signHttpRequest(
    const QString &method,
    const QUrl &url,
    const std::optional<QByteArray> &body,
    const DeviceIdentityKeyPair &keyPair,
    const QString &keyId,
    std::optional<uint64_t> createdOverride,
    std::optional<QString> nonceOverride)
{
    HttpSignatureHeaders result;

    bool pubOk = false;
    bool privOk = false;
    const QByteArray pubBytes = decodeStrictBase64UrlUnpadded(keyPair.publicKeyB64Url, &pubOk);
    QByteArray privBytes = decodeStrictBase64UrlUnpadded(keyPair.privateKeyB64Url, &privOk);
    ByteArrayCleanseGuard privGuard{privBytes};

    if (!pubOk || pubBytes.size() != kPublicKeyBytes
        || static_cast<unsigned char>(pubBytes[0]) != 0x04) {
        result.error = QStringLiteral("Invalid identity public key");
        return result;
    }
    if (!privOk || privBytes.size() != kPrivateKeyBytes) {
        result.error = QStringLiteral("Invalid identity private key");
        return result;
    }

    EvpPkeyPtr pkey = loadP256KeyPair(
        reinterpret_cast<const unsigned char *>(pubBytes.constData()),
        static_cast<size_t>(pubBytes.size()),
        reinterpret_cast<const unsigned char *>(privBytes.constData()),
        static_cast<size_t>(privBytes.size()));
    if (!pkey) {
        result.error = QStringLiteral("Failed to load identity keypair");
        return result;
    }

    const uint64_t created = createdOverride.value_or(
        static_cast<uint64_t>(QDateTime::currentSecsSinceEpoch()));
    QString nonce;
    if (nonceOverride.has_value()) {
        nonce = *nonceOverride;
    } else {
        std::array<unsigned char, kNonceBytes> nonceBytes{};
        if (RAND_bytes(nonceBytes.data(), kNonceBytes) != 1) {
            result.error = QStringLiteral("Failed to generate signature nonce");
            return result;
        }
        nonce = QString::fromLatin1(encodeBase64UrlUnpadded(nonceBytes.data(), kNonceBytes));
    }

    const bool hasBody = body.has_value();
    if (hasBody) {
        result.contentDigest = computeContentDigest(*body);
    }

    // Matches httpsig parameter order: created, nonce, alg, keyid
    const QByteArray components = hasBody
        ? QByteArrayLiteral("\"@method\" \"@authority\" \"@path\" \"content-digest\"")
        : QByteArrayLiteral("\"@method\" \"@authority\" \"@path\"");
    const QByteArray sigParams = QByteArrayLiteral("(") + components
        + QByteArrayLiteral(");created=") + QByteArray::number(static_cast<qulonglong>(created))
        + QByteArrayLiteral(";nonce=\"") + nonce.toUtf8()
        + QByteArrayLiteral("\";alg=\"") + QByteArray(kSignatureAlg)
        + QByteArrayLiteral("\";keyid=\"") + keyId.toUtf8() + QByteArrayLiteral("\"");

    QByteArray base;
    base.append("\"@method\": ");
    base.append(method.toUpper().toUtf8());
    base.append("\n\"@authority\": ");
    base.append(formatAuthority(url).toUtf8());
    base.append("\n\"@path\": ");
    base.append(formatPath(url).toUtf8());
    if (hasBody) {
        base.append("\n\"content-digest\": ");
        base.append(result.contentDigest);
    }
    base.append("\n\"@signature-params\": ");
    base.append(sigParams);

    EvpMdCtxPtr mdCtx(EVP_MD_CTX_new());
    if (!mdCtx) {
        result.error = QStringLiteral("Failed to allocate digest context");
        return result;
    }
    if (EVP_DigestSignInit_ex(mdCtx.get(), nullptr, "SHA256", nullptr, nullptr, pkey.get(), nullptr) != 1) {
        result.error = QStringLiteral("Failed to initialize ECDSA signing");
        return result;
    }

    size_t derLen = 0;
    if (EVP_DigestSign(mdCtx.get(),
                       nullptr,
                       &derLen,
                       reinterpret_cast<const unsigned char *>(base.constData()),
                       static_cast<size_t>(base.size())) != 1) {
        result.error = QStringLiteral("Failed to size ECDSA signature");
        return result;
    }

    QByteArray der(static_cast<qsizetype>(derLen), Qt::Uninitialized);
    if (EVP_DigestSign(mdCtx.get(),
                       reinterpret_cast<unsigned char *>(der.data()),
                       &derLen,
                       reinterpret_cast<const unsigned char *>(base.constData()),
                       static_cast<size_t>(base.size())) != 1) {
        result.error = QStringLiteral("Failed to sign request");
        return result;
    }
    der.resize(static_cast<qsizetype>(derLen));

    std::array<unsigned char, kRawSignatureBytes> p1363{};
    if (!derToP1363(reinterpret_cast<const unsigned char *>(der.constData()),
                    static_cast<size_t>(der.size()),
                    p1363)) {
        result.error = QStringLiteral("Failed to convert signature format");
        return result;
    }

    result.ok = true;
    result.signatureBase = base;
    result.signatureInput = QByteArray(kSignatureLabel) + QByteArrayLiteral("=") + sigParams;
    result.signature = QByteArray(kSignatureLabel) + QByteArrayLiteral("=:")
        + QByteArray(reinterpret_cast<const char *>(p1363.data()), kRawSignatureBytes).toBase64()
        + QByteArrayLiteral(":");
    return result;
}

bool DeviceIdentityCrypto::verifyRawSignature(
    const QByteArray &signatureBase,
    const QByteArray &signatureHeaderValue,
    const QString &publicKeyB64Url)
{
    const QByteArray prefix = QByteArray(kSignatureLabel) + QByteArrayLiteral("=:");
    if (!signatureHeaderValue.startsWith(prefix) || !signatureHeaderValue.endsWith(':')) {
        return false;
    }
    const QByteArray sigB64 = signatureHeaderValue.mid(prefix.size(), signatureHeaderValue.size() - prefix.size() - 1);
    const auto sigDecoded = QByteArray::fromBase64Encoding(
        sigB64, QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    if (sigDecoded.decodingStatus != QByteArray::Base64DecodingStatus::Ok
        || sigDecoded.decoded.size() != kRawSignatureBytes) {
        return false;
    }

    bool pubOk = false;
    const QByteArray pubBytes = decodeStrictBase64UrlUnpadded(publicKeyB64Url, &pubOk);
    if (!pubOk) {
        return false;
    }
    EvpPkeyPtr pubKey = loadP256PublicKey(
        reinterpret_cast<const unsigned char *>(pubBytes.constData()),
        static_cast<size_t>(pubBytes.size()));
    if (!pubKey) {
        return false;
    }

    const unsigned char *rawSig = reinterpret_cast<const unsigned char *>(sigDecoded.decoded.constData());
    BIGNUM *r = BN_bin2bn(rawSig, 32, nullptr);
    BIGNUM *s = BN_bin2bn(rawSig + 32, 32, nullptr);
    EcdsaSigPtr ecdsaSig(ECDSA_SIG_new());
    if (!r || !s || !ecdsaSig || ECDSA_SIG_set0(ecdsaSig.get(), r, s) != 1) {
        BN_free(r);
        BN_free(s);
        return false;
    }

    unsigned char *derBuf = nullptr;
    const int derLen = i2d_ECDSA_SIG(ecdsaSig.get(), &derBuf);
    if (derLen <= 0 || !derBuf) {
        OPENSSL_free(derBuf);
        return false;
    }
    struct OpensslFreeGuard {
        unsigned char *p;
        ~OpensslFreeGuard() noexcept { OPENSSL_free(p); }
    } derGuard{derBuf};

    EvpMdCtxPtr mdCtx(EVP_MD_CTX_new());
    if (!mdCtx) {
        return false;
    }
    if (EVP_DigestVerifyInit_ex(mdCtx.get(), nullptr, "SHA256", nullptr, nullptr, pubKey.get(), nullptr) != 1) {
        return false;
    }
    return EVP_DigestVerify(mdCtx.get(),
                            derBuf,
                            static_cast<size_t>(derLen),
                            reinterpret_cast<const unsigned char *>(signatureBase.constData()),
                            static_cast<size_t>(signatureBase.size())) == 1;
}

} // namespace EventPush
