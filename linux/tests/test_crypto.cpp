// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

#include "crypto/DeviceIdentityCrypto.h"
#include "crypto/WebPushCrypto.h"

#include <QByteArray>
#include <QString>
#include <QUrl>
#include <QtTest>

using EventPush::DeviceIdentityCrypto;
using EventPush::DeviceIdentityKeyPair;
using EventPush::WebPushCrypto;
using EventPush::WebPushKeySet;

namespace {

QByteArray fromB64Url(const char *str)
{
    return QByteArray::fromBase64(QByteArray(str), QByteArray::Base64UrlEncoding);
}

WebPushKeySet rfc8291AppendixAKeys()
{
    return WebPushKeySet{
        QStringLiteral("BCVxsr7N_eNgVRqvHtD0zTZsEc6-VV-JvLexhqUzORcxaOzi6-AYWXvTBHm4bjyPjs7Vd8pZGH6SRpkNtoIAiw4"),
        QStringLiteral("q1dXpw3UpT5VOmu_cf_v6ih07Aems3njxI-JWgLcM94"),
        QStringLiteral("BTBZMqHH6r4Tts7J_aSIgg"),
    };
}

} // namespace

class TestCrypto : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void decryptsRfc8291AppendixAVector()
    {
        const QByteArray ciphertext = fromB64Url(
            "DGv6ra1nlYgDCS1FRnbzlwAAEABBBP4z9KsN6nGRTbVYI_c7VJSPQTBtkgcy27mlmlMoZIIgDll6e3vCYLocInmYWAmS6TlzAC8wEqKK6PBru3jl7A_yl95bQpu6cVPTpK4Mqgkf1CXztLVBSt2Ks3oZwbuwXPXLWyouBWLVWGNWQexSgSxsj_Qulcy4a-fN");
        const QByteArray expected = "When I grow up, I want to be a watermelon";

        const auto res = WebPushCrypto::decrypt(ciphertext, rfc8291AppendixAKeys());
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.data, expected);
    }

    void decryptsRustCrossPlatformVector()
    {
        const QByteArray ciphertext = fromB64Url(
            "kw98bpyd7nW9nSB2iSm7xQAAALlBBM7ru1sVlNE1F-E7x52KpwI2AK_iHB-Rpv9cwmTKZ422vfhsh_uFQcqByoXyg_XbsjQI-d49XTiRqxeqlp765ZYGqtBlBLrSSAyZQqYlSGoZ7Z2uUZzr9-HkqPtHsgfhhVExj3Dmm0odp2LPKR6PwvOapgwn7WsTga13ExjEpWCMLkvV_mX1DsWbfrAH5GK-tr_b62o_IrremWBDJzbqGIj3Jw3k_cts65ErqWEb-MOC0QTx0VLZL7gR36JAkb1BYaWskxgWHe_IVN5buFp1PkBqdw4TNL2lv--HlzCjnStzc_deoc3i67LIfGt1mOcNbEZEWT2DG17LPw");
        const QByteArray expected =
            R"({"v":1,"id":"00000000-0000-4000-8000-000000000001","timestamp":1735265000000,"source":"monitor","type":"plain_text","payload":{"title":"Alert","body":"Disk usage 92%"}})";

        const auto res = WebPushCrypto::decrypt(ciphertext, rfc8291AppendixAKeys());
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.data, expected);
    }

    void generatedKeySetHasValidSizes()
    {
        const auto keysOpt = WebPushCrypto::generateKeySet();
        QVERIFY(keysOpt.has_value());
        const WebPushKeySet &keys = *keysOpt;
        QVERIFY(keys.isValid());
        QVERIFY(!keys.publicKeyB64Url.contains(QLatin1Char('=')));
        QVERIFY(!keys.privateKeyB64Url.contains(QLatin1Char('=')));
        QVERIFY(!keys.authSecretB64Url.contains(QLatin1Char('=')));

        const QByteArray pub = QByteArray::fromBase64(keys.publicKeyB64Url.toLatin1(), QByteArray::Base64UrlEncoding);
        const QByteArray priv = QByteArray::fromBase64(keys.privateKeyB64Url.toLatin1(), QByteArray::Base64UrlEncoding);
        const QByteArray auth = QByteArray::fromBase64(keys.authSecretB64Url.toLatin1(), QByteArray::Base64UrlEncoding);
        QCOMPARE(pub.size(), 65);
        QCOMPARE(static_cast<unsigned char>(pub[0]), static_cast<unsigned char>(0x04));
        QCOMPARE(priv.size(), 32);
        QCOMPARE(auth.size(), 16);
    }

    void roundTripEncryptDecrypt()
    {
        const auto keysOpt = WebPushCrypto::generateKeySet();
        QVERIFY(keysOpt.has_value());

        const QByteArray binaryPayload = QByteArray("\x00\x01hello\x00world\xff\xfe", 14);
        const auto enc1 = WebPushCrypto::encrypt(binaryPayload, keysOpt->publicKeyB64Url, keysOpt->authSecretB64Url);
        QVERIFY2(enc1.ok, qPrintable(enc1.error));
        const auto dec1 = WebPushCrypto::decrypt(enc1.data, *keysOpt);
        QVERIFY2(dec1.ok, qPrintable(dec1.error));
        QCOMPARE(dec1.data, binaryPayload);

        const QByteArray utf8Payload = QByteArray("磁盘告警：/data 使用率 92%");
        const auto enc2 = WebPushCrypto::encrypt(utf8Payload, keysOpt->publicKeyB64Url, keysOpt->authSecretB64Url);
        QVERIFY2(enc2.ok, qPrintable(enc2.error));
        const auto dec2 = WebPushCrypto::decrypt(enc2.data, *keysOpt);
        QVERIFY2(dec2.ok, qPrintable(dec2.error));
        QCOMPARE(dec2.data, utf8Payload);
    }

    void rejectsPlaintextWrongKeyTamperedAndMalformed()
    {
        const auto keysOpt = WebPushCrypto::generateKeySet();
        const auto otherOpt = WebPushCrypto::generateKeySet();
        QVERIFY(keysOpt.has_value());
        QVERIFY(otherOpt.has_value());

        const auto enc = WebPushCrypto::encrypt(QByteArrayLiteral("secret"),
                                                keysOpt->publicKeyB64Url,
                                                keysOpt->authSecretB64Url);
        QVERIFY2(enc.ok, qPrintable(enc.error));

        // Raw plaintext JSON rejected
        const QByteArray rawJson = R"({"v":1,"id":"1","type":"plain_text","timestamp":1,"payload":{"body":"spoof"}})";
        QVERIFY(!WebPushCrypto::decrypt(rawJson, *keysOpt).ok);

        // Wrong recipient keypair rejected
        QVERIFY(!WebPushCrypto::decrypt(enc.data, *otherOpt).ok);

        // Wrong auth secret rejected
        WebPushKeySet wrongAuth = *keysOpt;
        wrongAuth.authSecretB64Url = otherOpt->authSecretB64Url;
        QVERIFY(!WebPushCrypto::decrypt(enc.data, wrongAuth).ok);

        // Tampered ciphertext rejected
        QByteArray tampered = enc.data;
        tampered[tampered.size() - 1] = static_cast<char>(tampered[tampered.size() - 1] ^ 0xFF);
        QVERIFY(!WebPushCrypto::decrypt(tampered, *keysOpt).ok);

        // Invalid record size (< 18) rejected
        QByteArray badRs = enc.data;
        badRs[16] = 0;
        badRs[17] = 0;
        badRs[18] = 0;
        badRs[19] = 17;
        QVERIFY(!WebPushCrypto::decrypt(badRs, *keysOpt).ok);

        // Invalid idlen rejected
        QByteArray badIdLen = enc.data;
        badIdLen[20] = 33;
        QVERIFY(!WebPushCrypto::decrypt(badIdLen, *keysOpt).ok);

        // Truncated payload rejected
        QVERIFY(!WebPushCrypto::decrypt(QByteArray(102, '\0'), *keysOpt).ok);
    }

    void generatedIdentityKeyPairHasValidSizes()
    {
        const auto kpOpt = DeviceIdentityCrypto::generateKeyPair();
        QVERIFY(kpOpt.has_value());
        QVERIFY(kpOpt->isValid());
        QVERIFY(!kpOpt->publicKeyB64Url.contains(QLatin1Char('=')));
        QVERIFY(!kpOpt->privateKeyB64Url.contains(QLatin1Char('=')));

        const QByteArray pub = QByteArray::fromBase64(kpOpt->publicKeyB64Url.toLatin1(), QByteArray::Base64UrlEncoding);
        const QByteArray priv = QByteArray::fromBase64(kpOpt->privateKeyB64Url.toLatin1(), QByteArray::Base64UrlEncoding);
        QCOMPARE(pub.size(), 65);
        QCOMPARE(static_cast<unsigned char>(pub[0]), static_cast<unsigned char>(0x04));
        QCOMPARE(priv.size(), 32);
    }

    void matchesRustRfc9421CrossPlatformVector()
    {
        const DeviceIdentityKeyPair kp{
            QStringLiteral("BCVxsr7N_eNgVRqvHtD0zTZsEc6-VV-JvLexhqUzORcxaOzi6-AYWXvTBHm4bjyPjs7Vd8pZGH6SRpkNtoIAiw4"),
            QStringLiteral("q1dXpw3UpT5VOmu_cf_v6ih07Aems3njxI-JWgLcM94"),
        };
        const QUrl url(QStringLiteral("https://push.example.com:8080/api/v1/client/devices/dev-123"));
        const QByteArray body(R"({"enabled":false})");
        const auto signedHdrs = DeviceIdentityCrypto::signHttpRequest(
            QStringLiteral("PATCH"),
            url,
            body,
            kp,
            QStringLiteral("dev-123"),
            1735519600ULL,
            QStringLiteral("AAAAAAAAAAAAAAAAAAAAAA"));
        QVERIFY2(signedHdrs.ok, qPrintable(signedHdrs.error));

        const QByteArray expectedDigest = "sha-256=:Ws8/93tEIGd7WSMHHzA/rKunqSc6NGKEpmeidd8yUUY=:";
        const QByteArray expectedSigInput =
            R"(sig1=("@method" "@authority" "@path" "content-digest");created=1735519600;nonce="AAAAAAAAAAAAAAAAAAAAAA";alg="ecdsa-p256-sha256";keyid="dev-123")";
        const QByteArray expectedRustSig =
            "sig1=:EhZx9cgg2dHrs8Gb6mHlgpVTw1rTIizNCaHgtbidWBbgUD/1N+YPUxeOq0r1BGO11JNvSijJpQus+56VgedfDQ==:";
        const QByteArray expectedBase =
            "\"@method\": PATCH\n"
            "\"@authority\": push.example.com:8080\n"
            "\"@path\": /api/v1/client/devices/dev-123\n"
            "\"content-digest\": sha-256=:Ws8/93tEIGd7WSMHHzA/rKunqSc6NGKEpmeidd8yUUY=:\n"
            "\"@signature-params\": (\"@method\" \"@authority\" \"@path\" \"content-digest\");created=1735519600;nonce=\"AAAAAAAAAAAAAAAAAAAAAA\";alg=\"ecdsa-p256-sha256\";keyid=\"dev-123\"";

        QCOMPARE(signedHdrs.contentDigest, expectedDigest);
        QCOMPARE(signedHdrs.signatureInput, expectedSigInput);
        QCOMPARE(signedHdrs.signatureBase, expectedBase);
        QVERIFY(DeviceIdentityCrypto::verifyRawSignature(expectedBase, expectedRustSig, kp.publicKeyB64Url));
        QVERIFY(DeviceIdentityCrypto::verifyRawSignature(signedHdrs.signatureBase, signedHdrs.signature, kp.publicKeyB64Url));
    }

    void identitySignatureRoundTripAndTamperRejection()
    {
        const auto kpOpt = DeviceIdentityCrypto::generateKeyPair();
        const auto otherOpt = DeviceIdentityCrypto::generateKeyPair();
        QVERIFY(kpOpt.has_value());
        QVERIFY(otherOpt.has_value());

        const QUrl getUrl(QStringLiteral("https://push.example.com/api/v1/client/devices/dev-1"));
        const auto getSigned = DeviceIdentityCrypto::signHttpRequest(
            QStringLiteral("GET"), getUrl, std::nullopt, *kpOpt, QStringLiteral("dev-1"));
        QVERIFY2(getSigned.ok, qPrintable(getSigned.error));
        QVERIFY(getSigned.contentDigest.isEmpty());
        QVERIFY(DeviceIdentityCrypto::verifyRawSignature(getSigned.signatureBase, getSigned.signature, kpOpt->publicKeyB64Url));
        QVERIFY(!DeviceIdentityCrypto::verifyRawSignature(getSigned.signatureBase, getSigned.signature, otherOpt->publicKeyB64Url));
        QVERIFY(!DeviceIdentityCrypto::verifyRawSignature(getSigned.signatureBase + "x", getSigned.signature, kpOpt->publicKeyB64Url));
    }
};

QTEST_MAIN(TestCrypto)
#include "test_crypto.moc"
