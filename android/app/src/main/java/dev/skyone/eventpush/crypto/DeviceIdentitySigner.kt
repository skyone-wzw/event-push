// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.crypto

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import okhttp3.HttpUrl
import java.math.BigInteger
import java.security.KeyPairGenerator
import java.security.KeyStore
import java.security.PrivateKey
import java.security.SecureRandom
import java.security.Signature
import java.security.interfaces.ECPublicKey
import java.security.spec.ECGenParameterSpec
import java.util.Base64

data class SignedHttpHeaders(
    val contentDigest: String?,
    val signatureInput: String,
    val signature: String,
    val signatureBase: String,
)

/**
 * Pure JVM/JCA helpers for RFC 9421 (`ecdsa-p256-sha256`) + RFC 9530 (`Content-Digest`).
 */
object HttpMessageSignature {
    const val SIGNATURE_LABEL = "sig1"
    const val SIGNATURE_ALG = "ecdsa-p256-sha256"
    const val PAIRING_KEY_ID = "pairing"
    private const val COORDINATE_BYTES = 32
    private const val NONCE_BYTES = 16

    private val secureRandom = SecureRandom()

    fun formatAuthority(url: HttpUrl): String {
        val rawHost = url.host.lowercase()
        val host = if (':' in rawHost && !rawHost.startsWith('[')) {
            "[$rawHost]"
        } else {
            rawHost
        }
        val defaultPort = when (url.scheme.lowercase()) {
            "http" -> 80
            "https" -> 443
            else -> -1
        }
        return if (url.port == defaultPort || url.port <= 0) host else "$host:${url.port}"
    }

    fun formatPath(url: HttpUrl): String = url.encodedPath.ifEmpty { "/" }

    fun computeContentDigest(body: ByteArray): String {
        val digest = java.security.MessageDigest.getInstance("SHA-256").digest(body)
        return "sha-256=:${Base64.getEncoder().encodeToString(digest)}:"
    }

    fun generateNonce(): String {
        val bytes = ByteArray(NONCE_BYTES)
        secureRandom.nextBytes(bytes)
        return Base64.getUrlEncoder().withoutPadding().encodeToString(bytes)
    }

    fun buildSignatureParams(
        hasBody: Boolean,
        created: Long,
        nonce: String,
        keyId: String,
    ): String {
        val components = if (hasBody) {
            "\"@method\" \"@authority\" \"@path\" \"content-digest\""
        } else {
            "\"@method\" \"@authority\" \"@path\""
        }
        // Matches httpsig parameter order: created, nonce, alg, keyid
        return "($components);created=$created;nonce=\"$nonce\";alg=\"$SIGNATURE_ALG\";keyid=\"$keyId\""
    }

    fun buildSignatureBase(
        method: String,
        authority: String,
        path: String,
        contentDigest: String?,
        signatureParams: String,
    ): String {
        val sb = StringBuilder()
        sb.append("\"@method\": ").append(method.uppercase()).append('\n')
        sb.append("\"@authority\": ").append(authority.lowercase()).append('\n')
        sb.append("\"@path\": ").append(path.ifEmpty { "/" }).append('\n')
        if (contentDigest != null) {
            sb.append("\"content-digest\": ").append(contentDigest).append('\n')
        }
        sb.append("\"@signature-params\": ").append(signatureParams)
        return sb.toString()
    }

    fun encodeUncompressedP256PublicKey(pubKey: ECPublicKey): String {
        val point = pubKey.w
        val out = ByteArray(1 + COORDINATE_BYTES * 2)
        out[0] = 0x04
        writeFixedUnsigned(point.affineX, out, 1, COORDINATE_BYTES)
        writeFixedUnsigned(point.affineY, out, 1 + COORDINATE_BYTES, COORDINATE_BYTES)
        return Base64.getUrlEncoder().withoutPadding().encodeToString(out)
    }

    /**
     * Converts an ASN.1 DER ECDSA signature (`SEQUENCE { INTEGER r, INTEGER s }`)
     * into fixed-length IEEE P1363 format (`r || s`, 64 bytes for P-256).
     */
    fun derToP1363(der: ByteArray, componentLen: Int = COORDINATE_BYTES): ByteArray {
        require(der.size >= 8 && der[0] == 0x30.toByte()) { "Invalid DER signature" }
        var offset = 1
        val seqLen = readDerLength(der, offset).let { (len, next) ->
            offset = next
            len
        }
        require(offset + seqLen == der.size) { "Invalid DER sequence length" }

        require(offset < der.size && der[offset] == 0x02.toByte()) { "Missing DER r integer" }
        offset++
        val rLen = readDerLength(der, offset).let { (len, next) ->
            offset = next
            len
        }
        require(offset + rLen <= der.size && rLen > 0) { "Invalid DER r length" }
        val rBytes = der.copyOfRange(offset, offset + rLen)
        offset += rLen

        require(offset < der.size && der[offset] == 0x02.toByte()) { "Missing DER s integer" }
        offset++
        val sLen = readDerLength(der, offset).let { (len, next) ->
            offset = next
            len
        }
        require(offset + sLen == der.size && sLen > 0) { "Invalid DER s length" }
        val sBytes = der.copyOfRange(offset, offset + sLen)

        val out = ByteArray(componentLen * 2)
        copyNormalizedInteger(rBytes, out, 0, componentLen)
        copyNormalizedInteger(sBytes, out, componentLen, componentLen)
        return out
    }

    fun signWithPrivateKey(
        method: String,
        url: HttpUrl,
        body: ByteArray?,
        privateKey: PrivateKey,
        keyId: String,
        createdSeconds: Long = System.currentTimeMillis() / 1000L,
        nonce: String = generateNonce(),
    ): SignedHttpHeaders {
        val authority = formatAuthority(url)
        val path = formatPath(url)
        val contentDigest = body?.let { computeContentDigest(it) }
        val params = buildSignatureParams(
            hasBody = contentDigest != null,
            created = createdSeconds,
            nonce = nonce,
            keyId = keyId,
        )
        val base = buildSignatureBase(
            method = method,
            authority = authority,
            path = path,
            contentDigest = contentDigest,
            signatureParams = params,
        )

        val signer = Signature.getInstance("SHA256withECDSA")
        signer.initSign(privateKey)
        signer.update(base.toByteArray(Charsets.UTF_8))
        val rawSig = derToP1363(signer.sign(), COORDINATE_BYTES)

        return SignedHttpHeaders(
            contentDigest = contentDigest,
            signatureInput = "$SIGNATURE_LABEL=$params",
            signature = "$SIGNATURE_LABEL=:${Base64.getEncoder().encodeToString(rawSig)}:",
            signatureBase = base,
        )
    }

    private fun readDerLength(der: ByteArray, start: Int): Pair<Int, Int> {
        require(start < der.size) { "Truncated DER length" }
        val first = der[start].toInt() and 0xFF
        if ((first and 0x80) == 0) {
            return first to (start + 1)
        }
        val numBytes = first and 0x7F
        require(numBytes in 1..4 && start + 1 + numBytes <= der.size) { "Invalid DER length bytes" }
        var len = 0
        for (i in 0 until numBytes) {
            len = (len shl 8) or (der[start + 1 + i].toInt() and 0xFF)
        }
        return len to (start + 1 + numBytes)
    }

    private fun copyNormalizedInteger(raw: ByteArray, dest: ByteArray, destOffset: Int, targetLen: Int) {
        var srcStart = 0
        while (srcStart < raw.size - 1 && raw[srcStart] == 0.toByte()) {
            srcStart++
        }
        val sigLen = raw.size - srcStart
        require(sigLen <= targetLen) { "ECDSA integer exceeds curve size: $sigLen" }
        System.arraycopy(raw, srcStart, dest, destOffset + (targetLen - sigLen), sigLen)
    }

    private fun writeFixedUnsigned(value: BigInteger, dest: ByteArray, destOffset: Int, targetLen: Int) {
        val raw = value.toByteArray()
        copyNormalizedInteger(raw, dest, destOffset, targetLen)
    }
}

interface DeviceIdentitySigner {
    fun generateKeyPair(): String
    fun hasKeyPair(): Boolean
    fun deleteKeyPair()
    fun sign(method: String, url: HttpUrl, body: ByteArray?, keyId: String): SignedHttpHeaders
}

class AndroidKeyStoreIdentitySigner(
    private val alias: String = DEFAULT_ALIAS,
) : DeviceIdentitySigner {

    private fun loadKeyStore(): KeyStore =
        KeyStore.getInstance(KEYSTORE_PROVIDER).apply { load(null) }

    override fun generateKeyPair(): String {
        val ks = loadKeyStore()
        if (ks.containsAlias(alias)) {
            ks.deleteEntry(alias)
        }

        val kpg = KeyPairGenerator.getInstance(KeyProperties.KEY_ALGORITHM_EC, KEYSTORE_PROVIDER)
        kpg.initialize(
            KeyGenParameterSpec.Builder(alias, KeyProperties.PURPOSE_SIGN or KeyProperties.PURPOSE_VERIFY)
                .setAlgorithmParameterSpec(ECGenParameterSpec("secp256r1"))
                .setDigests(KeyProperties.DIGEST_SHA256)
                .build(),
        )
        val kp = kpg.generateKeyPair()
        return HttpMessageSignature.encodeUncompressedP256PublicKey(kp.public as ECPublicKey)
    }

    override fun hasKeyPair(): Boolean = loadKeyStore().containsAlias(alias)

    override fun deleteKeyPair() {
        val ks = loadKeyStore()
        if (ks.containsAlias(alias)) {
            ks.deleteEntry(alias)
        }
    }

    override fun sign(method: String, url: HttpUrl, body: ByteArray?, keyId: String): SignedHttpHeaders {
        val ks = loadKeyStore()
        val entry = ks.getEntry(alias, null) as? KeyStore.PrivateKeyEntry
            ?: throw IllegalStateException("设备身份密钥不存在")
        return HttpMessageSignature.signWithPrivateKey(
            method = method,
            url = url,
            body = body,
            privateKey = entry.privateKey,
            keyId = keyId,
        )
    }

    companion object {
        private const val KEYSTORE_PROVIDER = "AndroidKeyStore"
        private const val DEFAULT_ALIAS = "eventpush_device_identity"
    }
}
