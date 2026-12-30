# 事件格式与推送示例

向 EventPush 网关的 `POST /api/v1/events` 提交 JSON 对象。以下示例使用本机网关，运行前将 `<INGEST_TOKEN>` 替换为网关配置的上游令牌。

## 请求字段

| 字段 | 必填 | 说明 |
| :--- | :---: | :--- |
| `type` | 是 | 消息类型，决定 `payload` 的结构 |
| `payload` | 是 | 消息内容，使用 JSON 对象 |
| `id` | 否 | 事件 ID，省略或留空时由网关生成 UUID |
| `timestamp` | 否 | Unix 时间戳（毫秒），省略时使用网关当前时间 |
| `source` | 否 | 来源标签，如服务名或任务名 |

## 纯文本消息（`plain_text`）

`payload.body` 为必填的正文字符串，不能留空或只含空白字符。`payload.title` 为可选的标题字符串，默认为空字符串。

```bash
curl -X POST http://127.0.0.1:8080/api/v1/events \
  -H "Authorization: Bearer <INGEST_TOKEN>" \
  -H "Content-Type: application/json" \
  -d '{
    "type": "plain_text",
    "source": "monitor",
    "payload": {
      "title": "磁盘告警",
      "body": "/data 分区使用率已达 92%"
    }
  }'
```

## 备份报告（`backup_report`）

`payload` 描述一次备份的总体结果和各子任务的执行情况。

| 字段 | 必填 | 说明 |
| :--- | :---: | :--- |
| `status` | 是 | 总体状态，取值为 `success`、`partial` 或 `failed` |
| `host` | 是 | 主机名，去除首尾空白后不能为空 |
| `started_at` | 否 | 开始时间，非负 Unix 时间戳（秒） |
| `finished_at` | 否 | 结束时间，非负 Unix 时间戳（秒），不能早于开始时间 |
| `duration_secs` | 否 | 总耗时（非负整数秒），省略且起止时间齐全时由网关计算 |
| `message` | 否 | 补充信息或失败原因 |
| `tasks` | 否 | 子任务数组，默认为空数组 |

每个子任务都需要非空的 `name` 和 `status`。子任务状态可取 `success`、`failed` 或 `skipped`。可选字段为 `duration_secs`（非负整数秒）和 `message`（补充说明）。

客户端按设备本地时区显示起止时间。

```bash
curl -X POST http://127.0.0.1:8080/api/v1/events \
  -H "Authorization: Bearer <INGEST_TOKEN>" \
  -H "Content-Type: application/json" \
  -d '{
    "type": "backup_report",
    "source": "backup-cron",
    "payload": {
      "status": "failed",
      "host": "server-01",
      "started_at": 1735264800,
      "finished_at": 1735264820,
      "tasks": [
        { "name": "database", "status": "success", "duration_secs": 3 },
        { "name": "files", "status": "failed", "duration_secs": 15, "message": "exit=1" },
        { "name": "config", "status": "skipped", "message": "disabled" }
      ]
    }
  }'
```

## 推送结果

网关返回事件 ID（`event_id`）、已启用设备数（`total_devices`）、成功数（`succeeded`）和失败数（`failed`）。推送端点返回 HTTP 2xx 即计为成功。

如果 `failed` 大于 0，在 `results` 数组中查找 `ok` 为 `false` 的记录。`device_id` 标识投递失败的设备，`error` 说明失败原因。如果端点返回了 HTTP 响应，`status_code` 会给出状态码。

## 客户端解密后的事件

网关在加密前写入协议版本 `v`（当前为 `1`），并补齐缺失的 `id` 和 `timestamp`。客户端解密后得到的 JSON 对象示例如下。

```json
{
  "v": 1,
  "id": "0194e3f2-7c4d-7000-8000-123456789abc",
  "timestamp": 1735265000000,
  "source": "backup-cron",
  "type": "plain_text",
  "payload": {
    "title": "每日备份完成",
    "body": "数据库全量备份已上传，耗时 12s。"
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

- 解密校验：客户端拒绝未加密或认证校验失败的推送消息。
