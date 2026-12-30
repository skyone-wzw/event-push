// SPDX-FileCopyrightText: 2026 skyone-wzw
// SPDX-License-Identifier: AGPL-3.0-only

package dev.skyone.eventpush.data.network

import dev.skyone.eventpush.crypto.DeviceIdentitySigner
import dev.skyone.eventpush.crypto.HttpMessageSignature
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import okhttp3.HttpUrl
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import java.io.IOException
import java.util.concurrent.TimeUnit

@Serializable
data class RegisterDeviceRequest(
    @SerialName("pairing_code") val pairingCode: String,
    val name: String,
    val endpoint: String,
    val p256dh: String,
    val auth: String,
    @SerialName("identity_public_key") val identityPublicKey: String,
    val distributor: String? = null,
)

@Serializable
data class RegisterDeviceResponse(
    @SerialName("device_id") val deviceId: String,
    val enabled: Boolean,
)

@Serializable
data class UpdateDeviceRequest(
    val name: String? = null,
    val endpoint: String? = null,
    val p256dh: String? = null,
    val auth: String? = null,
    val distributor: String? = null,
    val enabled: Boolean? = null,
)

@Serializable
data class DeviceInfoResponse(
    @SerialName("device_id") val deviceId: String,
    val name: String,
    val endpoint: String,
    val distributor: String? = null,
    val enabled: Boolean,
)

class GatewayException(message: String, val statusCode: Int? = null, cause: Throwable? = null) :
    Exception(message, cause)

class GatewayApiClient(
    private val signer: DeviceIdentitySigner,
    private val json: Json = Json {
        ignoreUnknownKeys = true
        encodeDefaults = false
        explicitNulls = false
    },
    private val client: OkHttpClient = OkHttpClient.Builder()
        .connectTimeout(10, TimeUnit.SECONDS)
        .readTimeout(15, TimeUnit.SECONDS)
        .writeTimeout(15, TimeUnit.SECONDS)
        .build(),
) {
    private val jsonMediaType = "application/json; charset=utf-8".toMediaType()

    suspend fun checkHealth(baseUrl: String): Result<Unit> = execute {
        val url = parseUrl("${normalizeBaseUrl(baseUrl)}/health")
        val request = Request.Builder().url(url).get().build()
        client.newCall(request).execute().use { response ->
            if (!response.isSuccessful) {
                throw mapHttpError(response.code, isPairing = false)
            }
        }
    }

    suspend fun registerDevice(
        baseUrl: String,
        body: RegisterDeviceRequest,
    ): Result<RegisterDeviceResponse> = execute {
        val url = parseUrl("${normalizeBaseUrl(baseUrl)}/api/v1/client/devices")
        val bodyBytes = json.encodeToString(body).toByteArray(Charsets.UTF_8)
        val request = buildSignedRequest(
            method = "POST",
            url = url,
            bodyBytes = bodyBytes,
            keyId = HttpMessageSignature.PAIRING_KEY_ID,
        )
        performJsonRequest(request, isPairing = true) { resp ->
            json.decodeFromString<RegisterDeviceResponse>(resp)
        }
    }

    suspend fun getDevice(
        baseUrl: String,
        deviceId: String,
    ): Result<DeviceInfoResponse> = execute {
        val url = parseUrl("${normalizeBaseUrl(baseUrl)}/api/v1/client/devices/$deviceId")
        val request = buildSignedRequest(
            method = "GET",
            url = url,
            bodyBytes = null,
            keyId = deviceId,
        )
        performJsonRequest(request, isPairing = false) { resp ->
            json.decodeFromString<DeviceInfoResponse>(resp)
        }
    }

    suspend fun updateDevice(
        baseUrl: String,
        deviceId: String,
        patch: UpdateDeviceRequest,
    ): Result<DeviceInfoResponse> = execute {
        val url = parseUrl("${normalizeBaseUrl(baseUrl)}/api/v1/client/devices/$deviceId")
        val bodyBytes = json.encodeToString(patch).toByteArray(Charsets.UTF_8)
        val request = buildSignedRequest(
            method = "PATCH",
            url = url,
            bodyBytes = bodyBytes,
            keyId = deviceId,
        )
        performJsonRequest(request, isPairing = false) { resp ->
            json.decodeFromString<DeviceInfoResponse>(resp)
        }
    }

    suspend fun deleteDevice(
        baseUrl: String,
        deviceId: String,
    ): Result<Unit> = execute {
        val url = parseUrl("${normalizeBaseUrl(baseUrl)}/api/v1/client/devices/$deviceId")
        val request = buildSignedRequest(
            method = "DELETE",
            url = url,
            bodyBytes = null,
            keyId = deviceId,
        )
        client.newCall(request).execute().use { response ->
            if (!response.isSuccessful && response.code != 404) {
                throw mapHttpError(response.code, isPairing = false)
            }
        }
    }

    private fun buildSignedRequest(
        method: String,
        url: HttpUrl,
        bodyBytes: ByteArray?,
        keyId: String,
    ): Request {
        val signed = signer.sign(method, url, bodyBytes, keyId)
        val builder = Request.Builder()
            .url(url)
            .header("Signature-Input", signed.signatureInput)
            .header("Signature", signed.signature)
        if (signed.contentDigest != null) {
            builder.header("Content-Digest", signed.contentDigest)
        }
        val requestBody = bodyBytes?.toRequestBody(jsonMediaType)
        return builder.method(method, requestBody).build()
    }

    private suspend fun <T> execute(block: () -> T): Result<T> =
        withContext(Dispatchers.IO) {
            try {
                Result.success(block())
            } catch (e: CancellationException) {
                throw e
            } catch (e: GatewayException) {
                Result.failure(e)
            } catch (e: IOException) {
                Result.failure(GatewayException("无法连接服务器", cause = e))
            } catch (e: Exception) {
                Result.failure(GatewayException("请求失败，请重试", cause = e))
            }
        }

    private fun <T> performJsonRequest(
        request: Request,
        isPairing: Boolean,
        parse: (String) -> T,
    ): T {
        client.newCall(request).execute().use { response ->
            if (!response.isSuccessful) {
                throw mapHttpError(response.code, isPairing = isPairing)
            }
            val body = response.body?.string().orEmpty()
            return parse(body)
        }
    }

    private fun parseUrl(raw: String): HttpUrl =
        raw.toHttpUrlOrNull() ?: throw GatewayException("服务器地址格式无效")

    private fun mapHttpError(code: Int, isPairing: Boolean): GatewayException = when (code) {
        401 -> GatewayException(
            if (isPairing) "配对码无效或已过期" else "身份验证失败，请重新绑定",
            statusCode = code,
        )
        403 -> GatewayException("无权操作该设备", statusCode = code)
        404 -> GatewayException("设备不存在或已解绑", statusCode = code)
        429 -> GatewayException("尝试次数过多，请稍后再试", statusCode = code)
        in 400..499 -> GatewayException("请求被拒绝 ($code)", statusCode = code)
        else -> GatewayException("服务器错误 ($code)", statusCode = code)
    }

    companion object {
        fun normalizeBaseUrl(raw: String): String {
            val trimmed = raw.trim().trimEnd('/')
            val parsed = trimmed.toHttpUrlOrNull()
                ?: throw GatewayException("服务器地址格式无效")
            if (parsed.scheme != "http" && parsed.scheme != "https") {
                throw GatewayException("仅支持 http 或 https 地址")
            }
            return trimmed
        }
    }
}
