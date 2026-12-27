package dev.skyone.eventpush.crypto

import java.security.SecureRandom
import java.util.Base64
import javax.crypto.Cipher
import javax.crypto.spec.GCMParameterSpec
import javax.crypto.spec.SecretKeySpec

object AesGcmCrypto {
    private const val ALGORITHM = "AES"
    private const val TRANSFORMATION = "AES/GCM/NoPadding"
    private const val KEY_BYTES = 32
    private const val NONCE_BYTES = 12
    private const val TAG_BYTES = 16
    private const val TAG_BITS = TAG_BYTES * 8

    private val secureRandom = SecureRandom()

    fun generateKeyBase64(): String {
        val key = ByteArray(KEY_BYTES)
        secureRandom.nextBytes(key)
        return Base64.getEncoder().encodeToString(key)
    }

    /**
     * Decrypts a UTF-8 plain text Base64 payload formatted as:
     * `Nonce (12B) || Ciphertext || Tag (16B)` using AES-256-GCM without AAD.
     */
    fun decrypt(wireBytes: ByteArray, keyBase64: String): ByteArray {
        val encoded = wireBytes.toString(Charsets.UTF_8).trim()
        return decryptBase64(encoded, keyBase64)
    }

    fun decryptBase64(encoded: String, keyBase64: String): ByteArray {
        val keyBytes = Base64.getDecoder().decode(keyBase64.trim())
        require(keyBytes.size == KEY_BYTES) { "Invalid key length: ${keyBytes.size}" }

        val combined = Base64.getDecoder().decode(encoded.trim())
        require(combined.size >= NONCE_BYTES + TAG_BYTES) {
            "Ciphertext payload too short: ${combined.size}"
        }

        val iv = combined.copyOfRange(0, NONCE_BYTES)
        val ciphertextWithTag = combined.copyOfRange(NONCE_BYTES, combined.size)

        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(
            Cipher.DECRYPT_MODE,
            SecretKeySpec(keyBytes, ALGORITHM),
            GCMParameterSpec(TAG_BITS, iv),
        )
        return cipher.doFinal(ciphertextWithTag)
    }

    fun encryptBase64(
        plaintext: ByteArray,
        keyBase64: String,
        nonce: ByteArray? = null,
    ): String {
        val keyBytes = Base64.getDecoder().decode(keyBase64.trim())
        require(keyBytes.size == KEY_BYTES) { "Invalid key length: ${keyBytes.size}" }

        val iv = nonce ?: ByteArray(NONCE_BYTES).also { secureRandom.nextBytes(it) }
        require(iv.size == NONCE_BYTES) { "Invalid nonce length: ${iv.size}" }

        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(
            Cipher.ENCRYPT_MODE,
            SecretKeySpec(keyBytes, ALGORITHM),
            GCMParameterSpec(TAG_BITS, iv),
        )
        val ciphertextWithTag = cipher.doFinal(plaintext)
        val combined = ByteArray(NONCE_BYTES + ciphertextWithTag.size)
        System.arraycopy(iv, 0, combined, 0, NONCE_BYTES)
        System.arraycopy(ciphertextWithTag, 0, combined, NONCE_BYTES, ciphertextWithTag.size)
        return Base64.getEncoder().encodeToString(combined)
    }
}
