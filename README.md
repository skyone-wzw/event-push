# EventPush

EventPush 是面向内部服务的通知系统。上游服务向 Rust 事件网关提交 JSON 事件，网关为每台已启用的设备单独加密，通过 UnifiedPush 将消息投递到 Android 或 Linux 客户端。

- [数据传输时序](docs/sequence.md)
- [消息类型、字段说明与 curl 示例](docs/events.md)

> [!IMPORTANT]
> Vibe coding 警告
>
> 本项目绝大部分代码通过 Vibe coding 编写，AI 洁癖患者请绕行。
>
> 当前仅能保证主要设计思路、加密和密钥交换流程由人类完成。正在尝试阅读全部主要源码和加强测试。

## Rust 事件网关（`server/`）

### 环境变量

参考 `server/.env.example` 创建 `.env` 或直接通过环境变量传入：

| 变量名 | 必填 | 默认值 | 说明 |
| :--- | :---: | :--- | :--- |
| `LISTEN_ADDR` | 否 | `0.0.0.0:8080` | 监听地址 |
| `DATABASE_URL` | 否 | `sqlite://data/event_push.db?mode=rwc` | SQLite 数据库连接串 |
| `CLIENT_IP_SOURCE` | 否 | `ConnectInfo` | 客户端 IP 提取方式（`axum-client-ip`，如 `ConnectInfo`、`XRealIp`、`RightmostXForwardedFor`、`CfConnectingIp`） |
| `PUSH_TIMEOUT_SECS` | 否 | `10` | 单次推送请求超时（秒） |
| `PUSH_MAX_CONCURRENCY` | 否 | `16` | 并发推送上限 |
| `RUST_LOG` | 否 | `info,event_push_server=debug` | 日志级别 |

### 启动、配对与测试

```bash
cd server
cp .env.example .env
cargo run --release
```

生成一次性设备配对码（默认有效期 `5m`，最多错误尝试 `5` 次）：

```bash
cargo run --release -- pair --expires 5m
# 容器部署环境：
docker compose exec event-push-server event-push pair --expires 5m
```

管理上游发送令牌（`add` 默认不过期、允许全部消息类型；数据库仅保存 SHA-512 摘要，明文仅创建时输出一次）：

```bash
# 创建默认令牌（不过期 + 全部消息类型）
cargo run --release -- sender-token add --name monitor
# 创建带有效期和类型限制的令牌
cargo run --release -- sender-token add --name backup-cron --expires 1year --allow-type 1,2,3,4
# 查看令牌列表
cargo run --release -- sender-token list
# 吊销并删除令牌（支持名称或 ID，删除后同名可重新创建）
cargo run --release -- sender-token revoke backup-cron

# 容器部署环境：
docker compose exec event-push-server event-push sender-token add --name monitor
docker compose exec event-push-server event-push sender-token list
docker compose exec event-push-server event-push sender-token revoke monitor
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
# 反代部署时按需编辑 .env 设置 CLIENT_IP_SOURCE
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
| `POST` | `/api/v1/client/devices` | 一次性配对码 + RFC 9421 签名（`keyid="pairing"`） | 绑定设备（`pairing_code`, `name`, `endpoint`, `p256dh`, `auth`, `identity_public_key`, `distributor?`） |
| `GET` | `/api/v1/client/devices/{id}` | RFC 9421 签名（`keyid={id}`） | 查询设备信息 |
| `PATCH` | `/api/v1/client/devices/{id}` | RFC 9421 签名（`keyid={id}`） | 更新设备（`enabled`, `endpoint`, `name`, `p256dh` + `auth`, `distributor`） |
| `DELETE` | `/api/v1/client/devices/{id}` | RFC 9421 签名（`keyid={id}`） | 注销并删除设备 |
| `POST` | `/api/v1/events` | `Bearer <sender_token>` | 提交事件并广播至所有启用设备 |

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

构建已签名的 Release APK（已开启 R8 混淆与资源压缩）：

```bash
cp android/keystore.properties.example android/keystore.properties
# 按需填写 storeFile / storePassword / keyAlias / keyPassword
cd android && ./gradlew assembleRelease
```

Release APK 输出路径：`android/app/build/outputs/apk/release/app-release.apk`。

安装到已连接设备：

```bash
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

### 使用说明

1. 首次启动输入网关地址（支持 HTTPS 及内网 HTTP），连接成功后继续。
2. 在网关运行 `event-push pair --expires 5m` 获取一次性配对码，填入配对码与设备名称，选择已安装的推送服务（如 **ntfy**）并完成绑定。
3. 主页按消息类型展示卡片；点击进入对应记录页，点击状态栏通知可直接跳转并展开高亮对应消息。
4. 「备份通知」页支持按状态筛选（全部 / 成功 / 异常），卡片展示主机名、耗时、任务状态分布与子任务明细，展开后显示本地时区起止时间并提供复制与删除操作。
5. 各消息类型页面右上角可单独开关通知提醒或清空记录。
6. 全局「设置」提供推送总开关（关闭后服务端停止向该设备投递）、消息保留时间（支持 1 / 3 / 7 / 14 / 30 / 90 天或永久保留，默认 7 天）以及解除绑定功能。

## Linux 客户端（`linux/`）

### 环境要求

- CMake 3.24+、Ninja、C++20 编译器
- Qt 6.8+（`Core` / `Gui` / `Widgets` / `Quick` / `QuickControls2` / `Qml` / `Sql` / `Network` / `DBus` / `Test`）
- `KUnifiedPush`、`KF6Notifications`、`KF6StatusNotifierItem`、`KF6DBusAddons`、`KF6Kirigami`、`OpenSSL`、`brotli`（`libbrotlidec`）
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

1. 首次启动输入网关地址（支持 HTTPS 及内网 HTTP），连接成功后填入一次性配对码与设备名称并绑定本机推送服务。
2. 左侧导航栏展示消息分类、未读计数与静音状态，右侧展示对应消息记录；点击系统通知可直接唤起主窗口并展开高亮对应消息。
3. 「备份通知」页支持按状态筛选（全部 / 成功 / 异常），各消息类型页面支持单独开关通知提醒、全部标为已读或清空记录。
4. 全局「设置」提供推送总开关、消息保留时间（1 / 3 / 7 / 14 / 30 / 90 天或永久保留，默认 7 天）、「关闭窗口时最小化到托盘」开关以及解除绑定功能。

## 开源协议

本项目基于 [GNU Affero General Public License v3.0 only (AGPL-3.0-only)](LICENSE) 开源。
