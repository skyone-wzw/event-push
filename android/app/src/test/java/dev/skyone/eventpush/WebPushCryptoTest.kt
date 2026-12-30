// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import java.lang.reflect.InvocationTargetException
import java.security.GeneralSecurityException
import java.security.KeyPairGenerator
import java.security.interfaces.ECPrivateKey
import java.security.interfaces.ECPublicKey
import java.security.spec.ECGenParameterSpec
import java.util.Base64

class WebPushCryptoTest {

    private fun decodeB64Url(input: String): ByteArray = Base64.getUrlDecoder().decode(input)

    // tink is a runtime-only transitive dependency of org.unifiedpush.android:connector,
    // so the HybridDecrypt supertype is absent from the unit-test compile classpath.
    private fun buildDecryptor(
        publicKeyBytes: ByteArray = decodeB64Url(RFC8291_UA_PUBLIC),
        privateKeyBytes: ByteArray = decodeB64Url(RFC8291_UA_PRIVATE),
        authBytes: ByteArray = decodeB64Url(RFC8291_AUTH),
    ): Any {
        val builderClass = Class.forName(
            "com.google.crypto.tink.apps.fixed_webpush.WebPushHybridDecrypt\$Builder",
        )
        val builder = builderClass.getDeclaredConstructor().newInstance()
        builderClass.getMethod("withRecipientPublicKey", ByteArray::class.java)
            .invoke(builder, publicKeyBytes)
        builderClass.getMethod("withRecipientPrivateKey", ByteArray::class.java)
            .invoke(builder, privateKeyBytes)
        builderClass.getMethod("withAuthSecret", ByteArray::class.java)
            .invoke(builder, authBytes)
        return builderClass.getMethod("build").invoke(builder)
    }

    private fun buildDecryptorFromKeyPair(
        publicKey: ECPublicKey,
        privateKey: ECPrivateKey,
        authBytes: ByteArray,
    ): Any {
        val builderClass = Class.forName(
            "com.google.crypto.tink.apps.fixed_webpush.WebPushHybridDecrypt\$Builder",
        )
        val builder = builderClass.getDeclaredConstructor().newInstance()
        builderClass.getMethod("withRecipientPublicKey", ECPublicKey::class.java)
            .invoke(builder, publicKey)
        builderClass.getMethod("withRecipientPrivateKey", ECPrivateKey::class.java)
            .invoke(builder, privateKey)
        builderClass.getMethod("withAuthSecret", ByteArray::class.java)
            .invoke(builder, authBytes)
        return builderClass.getMethod("build").invoke(builder)
    }

    private fun invokeDecrypt(decryptor: Any, ciphertext: ByteArray): ByteArray {
        val method = decryptor.javaClass.getMethod("decrypt", ByteArray::class.java, ByteArray::class.java)
        return try {
            method.invoke(decryptor, ciphertext, null) as ByteArray
        } catch (e: InvocationTargetException) {
            throw e.targetException
        }
    }

    @Test
    fun decryptsRfc8291AppendixAVector() {
        val decryptor = buildDecryptor()
        val ciphertext = decodeB64Url(RFC8291_CIPHERTEXT)
        val plaintext = invokeDecrypt(decryptor, ciphertext)
        assertEquals(RFC8291_PLAINTEXT, plaintext.toString(Charsets.UTF_8))
    }

    @Test
    fun decryptsRustCrossPlatformVector() {
        val decryptor = buildDecryptor()
        val ciphertext = decodeB64Url(RUST_VECTOR_WIRE_B64URL)
        val plaintext = invokeDecrypt(decryptor, ciphertext)
        assertArrayEquals(
            RUST_VECTOR_PLAINTEXT.toByteArray(Charsets.UTF_8),
            plaintext,
        )
    }

    @Test
    fun rejectsWrongKeyWrongAuthTamperedPlaintextAndOversized() {
        val decryptor = buildDecryptor()
        val ciphertext = decodeB64Url(RUST_VECTOR_WIRE_B64URL)

        // Wrong recipient keypair
        val otherPair = KeyPairGenerator.getInstance("EC").apply {
            initialize(ECGenParameterSpec("secp256r1"))
        }.generateKeyPair()
        val wrongKeyDecryptor = buildDecryptorFromKeyPair(
            publicKey = otherPair.public as ECPublicKey,
            privateKey = otherPair.private as ECPrivateKey,
            authBytes = decodeB64Url(RFC8291_AUTH),
        )
        assertThrows(GeneralSecurityException::class.java) {
            invokeDecrypt(wrongKeyDecryptor, ciphertext)
        }

        // Wrong auth secret
        val wrongAuth = ByteArray(16) { 0x42 }
        val wrongAuthDecryptor = buildDecryptor(authBytes = wrongAuth)
        assertThrows(GeneralSecurityException::class.java) {
            invokeDecrypt(wrongAuthDecryptor, ciphertext)
        }

        // Tampered ciphertext byte
        val tampered = ciphertext.copyOf()
        tampered[tampered.lastIndex] = (tampered[tampered.lastIndex].toInt() xor 0xFF).toByte()
        assertThrows(GeneralSecurityException::class.java) {
            invokeDecrypt(decryptor, tampered)
        }

        // Raw plaintext JSON rejected
        assertThrows(GeneralSecurityException::class.java) {
            invokeDecrypt(decryptor, RUST_VECTOR_PLAINTEXT.toByteArray(Charsets.UTF_8))
        }

        // Oversized (> 4096 bytes) rejected
        assertThrows(GeneralSecurityException::class.java) {
            invokeDecrypt(decryptor, ByteArray(4097))
        }
    }

    companion object {
        private const val RFC8291_UA_PUBLIC =
            "BCVxsr7N_eNgVRqvHtD0zTZsEc6-VV-JvLexhqUzORcxaOzi6-AYWXvTBHm4bjyPjs7Vd8pZGH6SRpkNtoIAiw4"
        private const val RFC8291_UA_PRIVATE =
            "q1dXpw3UpT5VOmu_cf_v6ih07Aems3njxI-JWgLcM94"
        private const val RFC8291_AUTH =
            "BTBZMqHH6r4Tts7J_aSIgg"
        private const val RFC8291_CIPHERTEXT =
            "DGv6ra1nlYgDCS1FRnbzlwAAEABBBP4z9KsN6nGRTbVYI_c7VJSPQTBtkgcy27mlmlMoZIIgDll6e3vCYLocInmYWAmS6TlzAC8wEqKK6PBru3jl7A_yl95bQpu6cVPTpK4Mqgkf1CXztLVBSt2Ks3oZwbuwXPXLWyouBWLVWGNWQexSgSxsj_Qulcy4a-fN"
        private const val RFC8291_PLAINTEXT =
            "When I grow up, I want to be a watermelon"

        private const val RUST_VECTOR_WIRE_B64URL =
            "kw98bpyd7nW9nSB2iSm7xQAAALlBBM7ru1sVlNE1F-E7x52KpwI2AK_iHB-Rpv9cwmTKZ422vfhsh_uFQcqByoXyg_XbsjQI-d49XTiRqxeqlp765ZYGqtBlBLrSSAyZQqYlSGoZ7Z2uUZzr9-HkqPtHsgfhhVExj3Dmm0odp2LPKR6PwvOapgwn7WsTga13ExjEpWCMLkvV_mX1DsWbfrAH5GK-tr_b62o_IrremWBDJzbqGIj3Jw3k_cts65ErqWEb-MOC0QTx0VLZL7gR36JAkb1BYaWskxgWHe_IVN5buFp1PkBqdw4TNL2lv--HlzCjnStzc_deoc3i67LIfGt1mOcNbEZEWT2DG17LPw"
        private const val RUST_VECTOR_PLAINTEXT =
            """{"v":1,"id":"00000000-0000-4000-8000-000000000001","timestamp":1735265000000,"source":"monitor","type":"plain_text","payload":{"title":"Alert","body":"Disk usage 92%"}}"""
    }
}
