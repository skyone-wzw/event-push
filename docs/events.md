# 事件格式与推送示例

向 EventPush 网关的 `POST /api/v1/events` 提交 JSON 对象。以下示例使用本机网关，运行前先在网关创建发送令牌，并将 `<SENDER_TOKEN>` 替换为生成的明文令牌：

```bash
# 默认不过期、允许全部事件类型
event-push sender-token add --name monitor
# 或指定有效期与允许的事件类型
event-push sender-token add --name backup-cron --expires 1year --allow-type 1,2,3,4
```

## 请求字段

| 字段 | 必填 | 说明 |
| :--- | :---: | :--- |
| `type` | 是 | 正整数事件类型枚举，由上游指定 |
| `payload` | 是 | 事件内容 JSON 对象，网关原样透传 |
| `source` | 否 | 来源标签，如服务名或任务名（去首尾空白后为空时忽略） |

网关不解析或校验 `type` 的具体业务取值与 `payload` 内部字段。事件 `id`（UUID v7）与 `timestamp`（Unix 毫秒时间戳）由网关自动生成并填充。

## 纯文本消息（`type = 1`）

`payload.body` 为必填正文字符串，不能留空或只含空白字符。`payload.title` 为可选标题字符串，默认为空字符串。

```bash
curl -X POST http://127.0.0.1:8080/api/v1/events \
  -H "Authorization: Bearer <SENDER_TOKEN>" \
  -H "Content-Type: application/json" \
  -d '{
    "type": 1,
    "source": "monitor",
    "payload": {
      "title": "磁盘告警",
      "body": "/data 分区使用率已达 92%"
    }
  }'
```

## 备份报告（`type = 2`）

`payload` 描述一次备份的总体结果和各子任务的执行情况。

| 字段 | 必填 | 说明 |
| :--- | :---: | :--- |
| `status` | 是 | 总体状态整数枚举：`0` = 成功（`success`），`1` = 失败（`failed`），`2` = 部分失败（`partial`） |
| `host` | 是 | 主机名，去除首尾空白后不能为空 |
| `started_at` | 否 | 开始时间，非负 Unix 时间戳（秒） |
| `duration_secs` | 否 | 总耗时，非负整数（秒） |
| `message` | 否 | 补充信息或失败原因 |
| `tasks` | 否 | 子任务数组，默认为空数组 |

每个子任务字段如下：

| 字段 | 必填 | 说明 |
| :--- | :---: | :--- |
| `name` | 是 | 子任务名称，去除首尾空白后不能为空 |
| `status` | 是 | 子任务状态整数枚举：`0` = 成功（`success`），`1` = 失败（`failed`），`2` = 跳过（`skipped`） |
| `duration_secs` | 否 | 子任务耗时，非负整数（秒） |
| `message` | 否 | 补充说明 |

客户端按设备本地时区显示时间；当同时提供 `started_at` 与 `duration_secs` 时，客户端推算并展示起止时间区间。

```bash
curl -X POST http://127.0.0.1:8080/api/v1/events \
  -H "Authorization: Bearer <SENDER_TOKEN>" \
  -H "Content-Type: application/json" \
  -d '{
    "type": 2,
    "source": "backup-cron",
    "payload": {
      "status": 1,
      "host": "server-01",
      "started_at": 1735264800,
      "duration_secs": 20,
      "tasks": [
        { "name": "database", "status": 0, "duration_secs": 3 },
        { "name": "files", "status": 1, "duration_secs": 15, "message": "exit=1" },
        { "name": "config", "status": 2, "message": "disabled" }
      ]
    }
  }'
```

## 推送结果

网关返回事件 ID（`event_id`）、已启用设备数（`total_devices`）、成功数（`succeeded`）和失败数（`failed`）。推送端点返回 HTTP 2xx 即计为成功。

常见错误状态码：

- `401 Unauthorized`：缺少令牌、格式错误、令牌不存在、已吊销或已过期。
- `403 Forbidden`：令牌无权发送请求体指定的事件 `type`。
- `400 Bad Request`：`type` 不是正整数或请求参数不合法。
- `413 Payload Too Large`：序列化后的 JSON 超过 128 KiB 上限，或封装后的负载超过 3993 字节上限（均不会投递给任何设备）。
- `415 Unsupported Media Type`：请求头缺少或不是 `Content-Type: application/json`。
- `422 Unprocessable Entity`：请求体 JSON 字段类型不合法（如 `type` 不是整数或 `payload` 不是 JSON 对象）。

如果 `failed` 大于 0，在 `results` 数组中查找 `ok` 为 `false` 的记录。`results` 仅包含每台设备的 `device_id` 与布尔值 `ok`（最小脱敏信息，不向上游暴露端点 URL 或 HTTP 细节）；具体失败原因记录在网关日志与对应设备的 `last_push_status` 中。

## 负载封装格式（RFC 8291 明文层）

RFC 8291 加密后的标准密文上限为 4096 字节，扣除 103 字节协议开销后，明文可用长度为 **3993 字节**。明文采用 1 字节格式头加负载数据：

```text
| format (1 byte) | data (rest) |
```

| `format` 值 | 含义 |
| :---: | :--- |
| `0x01` | UTF-8 JSON 原文 |
| `0x02` | Brotli 压缩的 UTF-8 JSON |

网关在序列化的 JSON 超过 256 字节时自动尝试 Brotli 压缩；仅当压缩结果更小时采用 `0x02`，否则使用 `0x01`。网关限制序列化后的 JSON 原文不超过 128 KiB，客户端解包 `0x01`/`0x02` 帧时同样强制限制最大输出为 128 KiB。

## 解包后的事件 JSON

网关补充 `id`（UUID v7）和 `timestamp`（Unix 毫秒时间戳），并透传 `type`、`payload` 及可选的 `source`：

```json
{
  "id": "0194e3f2-7c4d-7000-8000-123456789abc",
  "timestamp": 1735265000000,
  "source": "backup-cron",
  "type": 2,
  "payload": {
    "status": 0,
    "host": "server-01",
    "started_at": 1735264800,
    "duration_secs": 20,
    "tasks": [
      { "name": "database", "status": 0, "duration_secs": 3 }
    ]
  }
}
```

## 传输加密格式

- 标准：[RFC 8291](https://www.rfc-editor.org/rfc/rfc8291)（Message Encryption for Web Push）与 [RFC 8188](https://www.rfc-editor.org/rfc/rfc8188)（`aes128gcm`）
- 密钥格式：客户端生成 NIST P-256 密钥对与 16 字节随机认证密钥 `auth`，将以下字段以无填充 Base64URL 编码提交给网关（`PATCH` 更新时必须成对提供）：
  - `p256dh`：65 字节未压缩 P-256 公钥（首字节 `0x04`）
  - `auth`：16 字节认证密钥
- 推送请求：网关每次投递时生成临时 P-256 密钥对和随机 16 字节 `salt`，按 `POST` 发送原始二进制密文及以下 HTTP 请求头：
  - `Content-Type: application/octet-stream`
  - `Content-Encoding: aes128gcm`
  - `TTL: 43200`
- 密文二进制结构（协议开销 103 字节；标准上限 4096 字节密文，对应明文上限 3993 字节）：

```text
Salt (16 bytes) || Record Size (4 bytes) || Key ID Len (1 byte = 65) || Ephemeral PubKey (65 bytes) || AES-128-GCM(Payload || 0x02) || Tag (16 bytes)
```

- 解密校验：客户端拒绝未加密、认证校验失败、格式头未知或解压超限的推送消息。
