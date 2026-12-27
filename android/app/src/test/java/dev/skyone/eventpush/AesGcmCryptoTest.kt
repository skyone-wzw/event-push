package dev.skyone.eventpush.crypto

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import java.util.Base64

class AesGcmCryptoTest {

    @Test
    fun decryptsRustCrossPlatformVector() {
        val keyB64 = "AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8="
        val wireB64 =
            "oKGio6SlpqeoqaqrnToKD3/6Lp0LAaXpJUrw7kCcaSCimnJcrD4Lsk+bRSzqRnfPghJjDW+sNPg5SrPJdjlqaha5dxsyKmoz1FK/gYOPsF0GkNTQxNLPKKPsv9W4ecjB5/u7F4EbV+7e6G+4rfBS22aMtbnut2c569eZTVwkQ4L8RfpFQ6C/wJZviW+xeMQTtmC6NXY1m/lmaL306rbJEpzq2MiUvtbV2rRVTKM4JoOTSD1rCCJlXb4gSzgRAFa93Dz4UQ=="
        val expectedPlaintext =
            """{"v":1,"id":"00000000-0000-4000-8000-000000000001","timestamp":1735265000000,"source":"monitor","type":"plain_text","payload":{"title":"Alert","body":"Disk usage 92%"}}"""

        val decrypted = AesGcmCrypto.decrypt(wireB64.toByteArray(Charsets.UTF_8), keyB64)
        assertEquals(expectedPlaintext, decrypted.toString(Charsets.UTF_8))
    }

    @Test
    fun generatedKeyIs32Bytes() {
        val keyB64 = AesGcmCrypto.generateKeyBase64()
        val keyBytes = Base64.getDecoder().decode(keyB64)
        assertEquals(32, keyBytes.size)
    }

    @Test
    fun roundTripEncryptDecrypt() {
        val keyB64 = AesGcmCrypto.generateKeyBase64()
        val plaintext = """{"v":1,"id":"abc","type":"plain_text","timestamp":1,"payload":{"body":"hi"}}"""
            .toByteArray(Charsets.UTF_8)

        val encoded = AesGcmCrypto.encryptBase64(plaintext, keyB64)
        val decoded = AesGcmCrypto.decrypt(encoded.toByteArray(Charsets.UTF_8), keyB64)
        assertEquals(plaintext.toString(Charsets.UTF_8), decoded.toString(Charsets.UTF_8))
    }

    @Test
    fun rejectsWrongKeyTamperedAndShortPayload() {
        val keyB64 = AesGcmCrypto.generateKeyBase64()
        val otherKeyB64 = AesGcmCrypto.generateKeyBase64()
        val encoded = AesGcmCrypto.encryptBase64("secret".toByteArray(Charsets.UTF_8), keyB64)

        assertThrows(Exception::class.java) {
            AesGcmCrypto.decryptBase64(encoded, otherKeyB64)
        }

        val raw = Base64.getDecoder().decode(encoded)
        raw[raw.lastIndex] = (raw[raw.lastIndex].toInt() xor 0xFF).toByte()
        val tampered = Base64.getEncoder().encodeToString(raw)
        assertThrows(Exception::class.java) {
            AesGcmCrypto.decryptBase64(tampered, keyB64)
        }

        val tooShort = Base64.getEncoder().encodeToString(ByteArray(27))
        assertThrows(IllegalArgumentException::class.java) {
            AesGcmCrypto.decryptBase64(tooShort, keyB64)
        }
    }
}
