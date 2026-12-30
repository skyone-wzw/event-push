package dev.skyone.eventpush.data.network

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.MediaType.Companion.toMediaType
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.RequestBody.Companion.toRequestBody
import java.io.IOException
import java.util.concurrent.TimeUnit

@Serializable
data class AuthVerifyResponse(
    val ok: Boolean,
    @SerialName("protocol_version") val protocolVersion: Int,
    @SerialName("server_version") val serverVersion: String,
)

@Serializable
data class RegisterDeviceRequest(
    val name: String,
    val endpoint: String,
    val p256dh: String,
    val auth: String,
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

    suspend fun verifyAuth(baseUrl: String, token: String): Result<AuthVerifyResponse> =
        execute {
            val url = "${normalizeBaseUrl(baseUrl)}/api/v1/client/auth/verify"
            val request = Request.Builder()
                .url(url)
                .header("Authorization", "Bearer ${token.trim()}")
                .get()
                .build()
            performJsonRequest(request) { body ->
                json.decodeFromString<AuthVerifyResponse>(body)
            }
        }

    suspend fun registerDevice(
        baseUrl: String,
        token: String,
        body: RegisterDeviceRequest,
    ): Result<RegisterDeviceResponse> = execute {
        val url = "${normalizeBaseUrl(baseUrl)}/api/v1/client/devices"
        val request = Request.Builder()
            .url(url)
            .header("Authorization", "Bearer ${token.trim()}")
            .post(json.encodeToString(body).toRequestBody(jsonMediaType))
            .build()
        performJsonRequest(request) { resp ->
            json.decodeFromString<RegisterDeviceResponse>(resp)
        }
    }

    suspend fun getDevice(
        baseUrl: String,
        token: String,
        deviceId: String,
    ): Result<DeviceInfoResponse> = execute {
        val url = "${normalizeBaseUrl(baseUrl)}/api/v1/client/devices/$deviceId"
        val request = Request.Builder()
            .url(url)
            .header("Authorization", "Bearer ${token.trim()}")
            .get()
            .build()
        performJsonRequest(request) { resp ->
            json.decodeFromString<DeviceInfoResponse>(resp)
        }
    }

    suspend fun updateDevice(
        baseUrl: String,
        token: String,
        deviceId: String,
        patch: UpdateDeviceRequest,
    ): Result<DeviceInfoResponse> = execute {
        val url = "${normalizeBaseUrl(baseUrl)}/api/v1/client/devices/$deviceId"
        val request = Request.Builder()
            .url(url)
            .header("Authorization", "Bearer ${token.trim()}")
            .patch(json.encodeToString(patch).toRequestBody(jsonMediaType))
            .build()
        performJsonRequest(request) { resp ->
            json.decodeFromString<DeviceInfoResponse>(resp)
        }
    }

    suspend fun deleteDevice(
        baseUrl: String,
        token: String,
        deviceId: String,
    ): Result<Unit> = execute {
        val url = "${normalizeBaseUrl(baseUrl)}/api/v1/client/devices/$deviceId"
        val request = Request.Builder()
            .url(url)
            .header("Authorization", "Bearer ${token.trim()}")
            .delete()
            .build()
        client.newCall(request).execute().use { response ->
            if (!response.isSuccessful && response.code != 404) {
                throw mapHttpError(response.code)
            }
        }
    }

    private suspend fun <T> execute(block: () -> T): Result<T> =
        withContext(Dispatchers.IO) {
            try {
                Result.success(block())
            } catch (e: GatewayException) {
                Result.failure(e)
            } catch (e: IOException) {
                Result.failure(GatewayException("无法连接服务器", cause = e))
            } catch (e: Exception) {
                Result.failure(GatewayException("请求失败，请重试", cause = e))
            }
        }

    private fun <T> performJsonRequest(request: Request, parse: (String) -> T): T {
        client.newCall(request).execute().use { response ->
            if (!response.isSuccessful) {
                throw mapHttpError(response.code)
            }
            val body = response.body?.string().orEmpty()
            return parse(body)
        }
    }

    private fun mapHttpError(code: Int): GatewayException = when (code) {
        401 -> GatewayException("访问令牌无效", statusCode = code)
        404 -> GatewayException("设备不存在或已解绑", statusCode = code)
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
