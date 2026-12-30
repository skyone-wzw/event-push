// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.events

import org.brotli.dec.BrotliInputStream
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream

object PayloadFrame {
    const val FORMAT_JSON: Byte = 0x01
    const val FORMAT_BROTLI_JSON: Byte = 0x02
    const val MAX_DECOMPRESSED_BYTES: Int = 128 * 1024

    fun unwrap(framed: ByteArray): ByteArray {
        require(framed.size >= 2) { "Framed payload too short" }
        val format = framed[0]
        return when (format) {
            FORMAT_JSON -> {
                require(framed.size - 1 <= MAX_DECOMPRESSED_BYTES) {
                    "Payload exceeds maximum allowed size"
                }
                framed.copyOfRange(1, framed.size)
            }
            FORMAT_BROTLI_JSON -> decompressBrotli(framed, 1, framed.size - 1)
            else -> {
                val hex = (format.toInt() and 0xFF).toString(16).padStart(2, '0')
                throw IllegalArgumentException("Unsupported payload format: 0x$hex")
            }
        }
    }

    private fun decompressBrotli(input: ByteArray, offset: Int, length: Int): ByteArray {
        val output = ByteArrayOutputStream()
        val buffer = ByteArray(4096)
        var total = 0
        BrotliInputStream(ByteArrayInputStream(input, offset, length)).use { stream ->
            while (true) {
                val read = stream.read(buffer)
                if (read == -1) {
                    break
                }
                if (read > 0) {
                    total += read
                    if (total > MAX_DECOMPRESSED_BYTES) {
                        throw IllegalArgumentException("Decompressed payload exceeds maximum allowed size")
                    }
                    output.write(buffer, 0, read)
                }
            }
        }
        return output.toByteArray()
    }
}
