# EventPush

面向内部使用的端到端加密通知系统，由 **Rust 事件网关**（`server/`）和 **Android 推送客户端**（`android/`）组成，基于 **UnifiedPush** 生态（适配 **ntfy**）投递消息。

## 架构概览

```text
上游服务 --(POST /api/v1/events, INGEST_TOKEN)--> Rust 事件网关
                                                    │  查询已启用设备
                                                    │  每设备独立 AES-256-GCM 加密
                                                    ▼
                                              UnifiedPush Endpoint (ntfy)
                                                    │
                                                    ▼
                                              Android ntfy 分发器
                                                    │
                                                    ▼
                                              EventPush 客户端
                                                解密 -> 解析事件 -> 本地存储 -> 通知
```

## 加密与事件协议

### 传输加密格式

- 算法：`AES-256-GCM`（32 字节密钥、12 字节随机 Nonce、16 字节 Tag，无 AAD）
- 密钥由 Android 客户端随机生成，Base64 编码后注册至服务端
- 每次向设备推送时生成独立 Nonce，推送请求体为 UTF-8 纯文本（`Content-Type: text/plain; charset=utf-8`），内容为以下字节序列的 Standard Base64 编码：

```text
Nonce (12 bytes) || Ciphertext || Tag (16 bytes)
```

### 明文事件结构

解密后的明文为统一 JSON 对象，通过 `type` 和 `payload` 扩展消息类型：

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

- `v`：协议版本，当前为 `1`
- `id`：事件唯一 ID（上游可省略，由网关自动生成 UUID）
- `timestamp`：Unix 毫秒时间戳（上游可省略，由网关补齐当前时间）
- `source`：可选来源标签
- `type`：事件类型，当前支持 `plain_text`、`backup_report`
- `payload`：事件数据，结构按 `type` 区分

#### `plain_text`

包含可选 `title` 与必填 `body`。

#### `backup_report`

结构化备份结果报告，用于客户端按状态与子任务展示：

```json
{
  "type": "backup_report",
  "source": "backup-cron",
  "payload": {
    "status": "success",
    "host": "server-01",
    "started_at": 1735264800,
    "finished_at": 1735264820,
    "duration_secs": 20,
    "tasks": [
      { "name": "database", "status": "success", "duration_secs": 3 },
      { "name": "files", "status": "success", "duration_secs": 15 },
      { "name": "config", "status": "success", "duration_secs": 2 }
    ]
  }
}
```

- `status`（必填）：总体状态，`success` / `partial` / `failed`
- `host`（必填）：主机名
- `started_at` / `finished_at`（可选）：Unix 秒级时间戳；客户端按设备本地时区显示
- `duration_secs`（可选）：总耗时（秒）；省略且同时提供起止时间时由服务端自动计算
- `message`（可选）：总体补充或失败说明
- `tasks`（可选）：子任务列表，每项包含 `name`（必填）、`status`（`success` / `failed` / `skipped`）、可选 `duration_secs`（秒）与可选 `message`

## Rust 事件网关（`server/`）

### 环境变量

参考 `server/.env.example` 创建 `.env` 或直接通过环境变量传入：

| 变量名 | 必填 | 默认值 | 说明 |
| :--- | :---: | :--- | :--- |
| `CLIENT_TOKEN` | 是 | - | Android 客户端访问鉴权令牌 |
| `INGEST_TOKEN` | 是 | - | 上游服务提交事件鉴权令牌 |
| `LISTEN_ADDR` | 否 | `0.0.0.0:8080` | 监听地址 |
| `DATABASE_URL` | 否 | `sqlite://data/event_push.db?mode=rwc` | SQLite 数据库连接串 |
| `PUSH_TIMEOUT_SECS` | 否 | `10` | 单次推送请求超时（秒） |
| `PUSH_MAX_CONCURRENCY` | 否 | `16` | 并发推送上限 |
| `RUST_LOG` | 否 | `info,event_push_server=debug` | 日志级别 |

### 启动与测试

```bash
cd server
cp .env.example .env
# 编辑 .env 设置 CLIENT_TOKEN 与 INGEST_TOKEN
cargo run --release
```

运行测试：

```bash
cd server
cargo test
```

### Docker 部署

根目录提供基于 Alpine 的多阶段镜像构建文件（`server/Dockerfile`）和 `docker-compose.yml`：

```bash
cp .env.example .env
# 编辑 .env 设置 CLIENT_TOKEN 与 INGEST_TOKEN
docker compose up -d --build
```

SQLite 数据文件持久化在命名卷 `event-push-data`（容器内 `/data/event_push.db`）。查看状态与日志：

```bash
docker compose ps
docker compose logs -f event-push-server
```

### API 接口

| 方法 | 路径 | 鉴权 | 说明 |
| :--- | :--- | :--- | :--- |
| `GET` | `/health` | 无 | 健康检查 |
| `GET` | `/api/v1/client/auth/verify` | `Bearer CLIENT_TOKEN` | 验证客户端令牌 |
| `POST` | `/api/v1/client/devices` | `Bearer CLIENT_TOKEN` | 注册设备（`name`, `endpoint`, `aes_key`, `distributor?`） |
| `GET` | `/api/v1/client/devices/{id}` | `Bearer CLIENT_TOKEN` | 查询设备信息 |
| `PATCH` | `/api/v1/client/devices/{id}` | `Bearer CLIENT_TOKEN` | 更新设备（`enabled`, `endpoint`, `name`, `aes_key`, `distributor`） |
| `DELETE` | `/api/v1/client/devices/{id}` | `Bearer CLIENT_TOKEN` | 注销并删除设备 |
| `POST` | `/api/v1/events` | `Bearer INGEST_TOKEN` | 提交事件并广播至所有启用设备 |

### 推送示例

纯文本消息：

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

备份报告：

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

## Android 客户端（`android/`）

### 环境要求

- Android 16+（`minSdk = 36`）
- 设备已安装 UnifiedPush 分发器（如 **ntfy**）

### 构建与测试

```bash
cd android
export ANDROID_HOME=/path/to/Android/Sdk
./gradlew testDebugUnitTest assembleDebug
```

调试 APK 输出路径：`android/app/build/outputs/apk/debug/app-debug.apk`。

安装到已连接设备：

```bash
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

### 使用说明

1. 首次启动输入网关地址（支持 HTTPS 及内网 HTTP）和 `CLIENT_TOKEN`，验证通过后继续。
2. 填写设备名称，选择已安装的推送服务（如 **ntfy**），完成绑定。
3. 主页按消息类型展示卡片（「纯文本消息」「备份通知」）；点击进入对应记录页，点击状态栏通知可直接跳转并展开高亮对应消息。
4. 「备份通知」页支持按状态筛选（全部 / 成功 / 异常），卡片展示主机名、耗时、任务状态分布与子任务明细，展开后显示本地时区起止时间并提供复制与删除操作。
5. 各消息类型页面右上角可单独开关通知提醒或清空记录。
6. 全局「设置」提供推送总开关（关闭后服务端停止向该设备投递）、消息保留时间（支持 1 / 3 / 7 / 14 / 30 / 90 天或永久保留，默认 7 天）以及解除绑定功能。

## Linux 客户端（`linux/`）

### 环境要求

- CMake 3.24+、Ninja、C++20 编译器
- Qt 6（`Core` / `Gui` / `Widgets` / `Quick` / `QuickControls2` / `Qml` / `Sql` / `Network` / `DBus` / `Test`）
- `KUnifiedPush`、`KF6Notifications`、`KF6StatusNotifierItem`、`KF6DBusAddons`、`KF6Kirigami`、`OpenSSL`
- 已安装并运行的 UnifiedPush 分发器（如 `kunifiedpush-distributor`）

### 构建与测试

```bash
cmake -S linux -B linux/build -G Ninja -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build linux/build
ctest --test-dir linux/build --output-on-failure
```

### 安装

```bash
cmake --install linux/build
```

安装完成后可通过以下命令确认 D-Bus 激活服务已注册：

```bash
busctl --user --activatable | grep dev.skyone.eventpush
```

### 使用说明

1. 首次启动输入网关地址（支持 HTTPS 及内网 HTTP）和 `CLIENT_TOKEN`，验证通过后填写设备名称并绑定本机推送服务。
2. 左侧导航栏展示消息分类（「纯文本消息」「备份通知」）、未读计数与静音状态，右侧展示对应消息记录；点击系统通知可直接唤起主窗口并展开高亮对应消息。
3. 「备份通知」页支持按状态筛选（全部 / 成功 / 异常），各消息类型页面支持单独开关通知提醒、全部标为已读或清空记录。
4. 全局「设置」提供推送总开关、消息保留时间（1 / 3 / 7 / 14 / 30 / 90 天或永久保留，默认 7 天）、「关闭窗口时最小化到托盘」开关以及解除绑定功能。
