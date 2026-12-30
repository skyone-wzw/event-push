# 数据传输时序

## 1. 设备配对与日常管理

```mermaid
sequenceDiagram
    participant A as 管理员
    participant C as EventPush 客户端
    participant D as 本机分发器
    participant G as Rust 事件网关

    Note over A,C: 首次绑定设备
    A->>G: event-push pair --expires 5m
    G-->>A: 输出一次性配对码
    C->>G: GET /health（检测连通性）
    G-->>C: 200 OK
    A->>C: 输入配对码、设备名称并选择推送服务
    C->>C: 生成独立身份密钥对（ECDSA P-256）
    C->>D: 申请推送端点
    D-->>C: 返回端点 URL
    C->>C: 生成 RFC 8291 推送密钥对与 auth
    C->>G: POST /api/v1/client/devices<br/>配对码、身份公钥、推送订阅与 RFC 9421 签名
    G->>G: 校验签名并在事务内原子消费配对码<br/>写入设备信息至 SQLite
    G-->>C: 返回设备 ID 和启用状态
    C->>C: 丢弃配对码，保存设备 ID 与身份私钥

    Note over C,G: 日常设备管理（GET / PATCH / DELETE）
    C->>G: 请求携带 RFC 9421 签名（keyid = device_id）
    G->>G: 查询身份公钥、验签并校验设备归属
    G-->>C: 返回操作结果
```

## 2. 上游发送令牌签发与管理

```mermaid
sequenceDiagram
    participant A as 管理员
    participant G as Rust 事件网关（CLI）
    participant S as 上游服务

    Note over A,S: 签发令牌
    A->>G: event-push sender-token add --name <name> [--expires 1year] [--allow-type 1,2,3,4]
    G->>G: 生成随机令牌（384 bit）并计算 SHA-512 摘要
    G->>G: 仅将摘要与权限配置写入 SQLite
    G-->>A: 一次性输出明文令牌
    A->>S: 配置发送令牌

    Note over A,G: 查询与吊销
    A->>G: event-push sender-token list
    G-->>A: 输出令牌元信息（不含明文与摘要）
    A->>G: event-push sender-token revoke <name_or_id>
    G->>G: 删除对应令牌记录并立即失效
    G-->>A: 返回吊销结果
```

## 3. 事件推送与客户端接收

```mermaid
sequenceDiagram
    participant C as EventPush 客户端
    participant D as 本机分发器
    participant P as 推送服务（如 ntfy）
    participant G as Rust 事件网关
    participant S as 上游服务

    S->>G: POST /api/v1/events<br/>Bearer <sender_token> 和事件 JSON
    G->>G: 计算 SHA-512 摘要校验令牌存在性、有效期与 type 权限
    G->>G: 补充 id 与 timestamp<br/>封装帧并透传 payload
    G->>G: 查询已启用的设备（超 3993 字节返回 413）
    Note over G,P: 网关并发投递，以下以一台设备为例
    G->>G: 用设备公钥和 auth 按 RFC 8291 加密
    G->>P: 向设备端点发送二进制密文
    par 网关统计投递结果
        P-->>G: 返回 HTTP 状态码
        G->>G: 记录并汇总各设备的结果
        G-->>S: 返回事件 ID、成功数、<br/>失败数和设备明细
    and 客户端接收消息
        P->>D: 推送密文
        D->>C: 转交密文
        C->>C: 解密并校验认证标签、解包<br/>校验事件并在本地去重保存
        C->>C: 按提醒设置显示新消息通知
    end
```

网关收到推送端点的 HTTP 2xx 响应即计为成功。网关不会等待客户端确认收件。
