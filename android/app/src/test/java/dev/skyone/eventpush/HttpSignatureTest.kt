// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush

import dev.skyone.eventpush.crypto.HttpMessageSignature
import okhttp3.HttpUrl.Companion.toHttpUrl
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.math.BigInteger
import java.security.KeyFactory
import java.security.KeyPairGenerator
import java.security.Signature
import java.security.interfaces.ECPublicKey
import java.security.spec.ECGenParameterSpec
import java.security.spec.ECPoint
import java.security.spec.ECPublicKeySpec
import java.util.Base64

class HttpSignatureTest {

    @Test
    fun matchesRustRfc9421CrossPlatformVector() {
        val url = "https://push.example.com:8080/api/v1/client/devices/dev-123".toHttpUrl()
        val body = """{"enabled":false}""".toByteArray(Charsets.UTF_8)
        val created = 1735519600L
        val nonce = "AAAAAAAAAAAAAAAAAAAAAA"

        val digest = HttpMessageSignature.computeContentDigest(body)
        assertEquals(RUST_CONTENT_DIGEST, digest)

        val params = HttpMessageSignature.buildSignatureParams(
            hasBody = true,
            created = created,
            nonce = nonce,
            keyId = "dev-123",
        )
        assertEquals(RUST_SIGNATURE_INPUT, "sig1=$params")

        val base = HttpMessageSignature.buildSignatureBase(
            method = "PATCH",
            authority = HttpMessageSignature.formatAuthority(url),
            path = HttpMessageSignature.formatPath(url),
            contentDigest = digest,
            signatureParams = params,
        )
        assertEquals(RUST_BASE, base)

        // Verify the Rust-produced 64-byte P1363 signature with JCA ECDSA P-256
        val pubBytes = Base64.getUrlDecoder().decode(RUST_PUBKEY_B64URL)
        val x = BigInteger(1, pubBytes.copyOfRange(1, 33))
        val y = BigInteger(1, pubBytes.copyOfRange(33, 65))
        val paramsSpec = java.security.AlgorithmParameters.getInstance("EC").apply {
            init(ECGenParameterSpec("secp256r1"))
        }.getParameterSpec(java.security.spec.ECParameterSpec::class.java)
        val ecPub = KeyFactory.getInstance("EC").generatePublic(
            ECPublicKeySpec(ECPoint(x, y), paramsSpec),
        )

        val sigB64 = RUST_SIGNATURE.removePrefix("sig1=:").removeSuffix(":")
        val p1363 = Base64.getDecoder().decode(sigB64)
        assertEquals(64, p1363.size)
        val der = p1363ToDer(p1363)

        val verifier = Signature.getInstance("SHA256withECDSA")
        verifier.initVerify(ecPub)
        verifier.update(base.toByteArray(Charsets.UTF_8))
        assertTrue(verifier.verify(der))
    }

    @Test
    fun derToP1363HandlesShortAndLeadingZeroIntegers() {
        val r = ByteArray(32) { it.toByte() }.also { it[0] = 0x80.toByte() } // needs 0x00 prefix in DER
        val s = ByteArray(32) { 0x05.toByte() }.also { it[0] = 0x00 } // 31 significant bytes
        val expected = r + s
        val der = p1363ToDer(expected)
        val converted = HttpMessageSignature.derToP1363(der, 32)
        assertTrue(expected.contentEquals(converted))
    }

    @Test
    fun signAndVerifyRoundTripGetAndPatch() {
        val kp = KeyPairGenerator.getInstance("EC").apply {
            initialize(ECGenParameterSpec("secp256r1"))
        }.generateKeyPair()
        val pubB64 = HttpMessageSignature.encodeUncompressedP256PublicKey(kp.public as ECPublicKey)
        assertEquals(65, Base64.getUrlDecoder().decode(pubB64).size)

        val getUrl = "https://push.example.com/api/v1/client/devices/dev-1".toHttpUrl()
        val getSigned = HttpMessageSignature.signWithPrivateKey("GET", getUrl, null, kp.private, "dev-1")
        assertEquals(null, getSigned.contentDigest)
        assertTrue(verifyWithPublicKey(getSigned, kp.public as ECPublicKey))

        val patchUrl = "http://127.0.0.1:8080/api/v1/client/devices/dev-1".toHttpUrl()
        val patchBody = """{"enabled":false}""".toByteArray(Charsets.UTF_8)
        val patchSigned = HttpMessageSignature.signWithPrivateKey("PATCH", patchUrl, patchBody, kp.private, "dev-1")
        assertEquals(HttpMessageSignature.computeContentDigest(patchBody), patchSigned.contentDigest)
        assertTrue(verifyWithPublicKey(patchSigned, kp.public as ECPublicKey))
    }

    private fun verifyWithPublicKey(
        signed: dev.skyone.eventpush.crypto.SignedHttpHeaders,
        pubKey: ECPublicKey,
    ): Boolean {
        val b64 = signed.signature.removePrefix("sig1=:").removeSuffix(":")
        val p1363 = Base64.getDecoder().decode(b64)
        assertEquals(64, p1363.size)
        val verifier = Signature.getInstance("SHA256withECDSA")
        verifier.initVerify(pubKey)
        verifier.update(signed.signatureBase.toByteArray(Charsets.UTF_8))
        return verifier.verify(p1363ToDer(p1363))
    }

    private fun p1363ToDer(p1363: ByteArray): ByteArray {
        fun encodeInt(raw: ByteArray): ByteArray {
            var start = 0
            while (start < raw.size - 1 && raw[start] == 0.toByte()) start++
            val slice = raw.copyOfRange(start, raw.size)
            val body = if ((slice[0].toInt() and 0x80) != 0) byteArrayOf(0) + slice else slice
            return byteArrayOf(0x02, body.size.toByte()) + body
        }
        val rDer = encodeInt(p1363.copyOfRange(0, 32))
        val sDer = encodeInt(p1363.copyOfRange(32, 64))
        val seq = rDer + sDer
        return byteArrayOf(0x30, seq.size.toByte()) + seq
    }

    companion object {
        private const val RUST_PUBKEY_B64URL =
            "BCVxsr7N_eNgVRqvHtD0zTZsEc6-VV-JvLexhqUzORcxaOzi6-AYWXvTBHm4bjyPjs7Vd8pZGH6SRpkNtoIAiw4"
        private const val RUST_CONTENT_DIGEST =
            "sha-256=:Ws8/93tEIGd7WSMHHzA/rKunqSc6NGKEpmeidd8yUUY=:"
        private const val RUST_SIGNATURE_INPUT =
            """sig1=("@method" "@authority" "@path" "content-digest");created=1735519600;nonce="AAAAAAAAAAAAAAAAAAAAAA";alg="ecdsa-p256-sha256";keyid="dev-123""""
        private const val RUST_SIGNATURE =
            "sig1=:EhZx9cgg2dHrs8Gb6mHlgpVTw1rTIizNCaHgtbidWBbgUD/1N+YPUxeOq0r1BGO11JNvSijJpQus+56VgedfDQ==:"
        private const val RUST_BASE =
            "\"@method\": PATCH\n\"@authority\": push.example.com:8080\n\"@path\": /api/v1/client/devices/dev-123\n\"content-digest\": sha-256=:Ws8/93tEIGd7WSMHHzA/rKunqSc6NGKEpmeidd8yUUY=:\n\"@signature-params\": (\"@method\" \"@authority\" \"@path\" \"content-digest\");created=1735519600;nonce=\"AAAAAAAAAAAAAAAAAAAAAA\";alg=\"ecdsa-p256-sha256\";keyid=\"dev-123\""
    }
}
