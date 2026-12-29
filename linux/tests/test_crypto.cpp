#include "crypto/AesGcmCrypto.h"

#include <QByteArray>
#include <QString>
#include <QtTest>

using EventPush::AesGcmCrypto;

class TestCrypto : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void decryptsRustCrossPlatformVector()
    {
        const QString keyB64 = QStringLiteral("AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8=");
        const QByteArray wireBytes =
            "oKGio6SlpqeoqaqrnToKD3/6Lp0LAaXpJUrw7kCcaSCimnJcrD4Lsk+bRSzqRnfPghJjDW+sNPg5SrPJdjlqaha5dxsyKmoz1FK/gYOPsF0GkNTQxNLPKKPsv9W4ecjB5/u7F4EbV+7e6G+4rfBS22aMtbnut2c569eZTVwkQ4L8RfpFQ6C/wJZviW+xeMQTtmC6NXY1m/lmaL306rbJEpzq2MiUvtbV2rRVTKM4JoOTSD1rCCJlXb4gSzgRAFa93Dz4UQ==";
        const QByteArray expected =
            R"({"v":1,"id":"00000000-0000-4000-8000-000000000001","timestamp":1735265000000,"source":"monitor","type":"plain_text","payload":{"title":"Alert","body":"Disk usage 92%"}})";

        const auto res = AesGcmCrypto::decrypt(wireBytes, keyB64);
        QVERIFY2(res.ok, qPrintable(res.error));
        QCOMPARE(res.data, expected);
    }

    void generatedKeyIs32Bytes()
    {
        const QString keyB64 = AesGcmCrypto::generateKeyBase64();
        QVERIFY(!keyB64.isEmpty());
        QCOMPARE(QByteArray::fromBase64(keyB64.toLatin1()).size(), 32);
    }

    void roundTripEncryptDecrypt()
    {
        const QString keyB64 = AesGcmCrypto::generateKeyBase64();
        const QByteArray plaintext =
            R"({"v":1,"id":"abc","type":"plain_text","timestamp":1,"payload":{"body":"hello"}})";

        const auto enc = AesGcmCrypto::encryptBase64(plaintext, keyB64);
        QVERIFY2(enc.ok, qPrintable(enc.error));

        const auto dec = AesGcmCrypto::decrypt(enc.encodedBase64.toUtf8(), keyB64);
        QVERIFY2(dec.ok, qPrintable(dec.error));
        QCOMPARE(dec.data, plaintext);
    }

    void rejectsWrongKeyTamperedAndShortPayload()
    {
        const QString keyB64 = AesGcmCrypto::generateKeyBase64();
        const QString otherKeyB64 = AesGcmCrypto::generateKeyBase64();

        const auto enc = AesGcmCrypto::encryptBase64(QByteArrayLiteral("secret"), keyB64);
        QVERIFY(enc.ok);

        const auto wrongKey = AesGcmCrypto::decryptBase64(enc.encodedBase64, otherKeyB64);
        QVERIFY(!wrongKey.ok);

        QByteArray raw = QByteArray::fromBase64(enc.encodedBase64.toLatin1());
        raw[raw.size() - 1] = static_cast<char>(raw[raw.size() - 1] ^ 0xFF);
        const auto tampered = AesGcmCrypto::decryptBase64(QString::fromLatin1(raw.toBase64()), keyB64);
        QVERIFY(!tampered.ok);

        const QString tooShort = QString::fromLatin1(QByteArray(27, '\0').toBase64());
        const auto shortRes = AesGcmCrypto::decryptBase64(tooShort, keyB64);
        QVERIFY(!shortRes.ok);
    }
};

QTEST_MAIN(TestCrypto)
#include "test_crypto.moc"
