# EventPush 的 Debian 13 (trixie) 打包

> [!NOTE]
> 本构建脚本仅用于测试。

使用 Docker 容器在 Debian 13 (`debian:trixie`) 环境下构建 `.deb` 安装包，并在干净的容器中验证安装与启动。

> 由于 Debian 13 官方仓库尚未收录 `KUnifiedPush`，构建镜像会从源码静态编译客户端库 `KUnifiedPush`（`KUNIFIEDPUSH_CLIENT_ONLY=ON`），使生成的 `.deb` 不依赖任何第三方 APT 源即可直接安装。

## 使用方法

在仓库根目录或 `linux/debian/` 下运行：

```bash
cd linux/debian
./build.sh
```

生成的 `.deb` 包与构建元数据位于 `linux/debian/out/`。

构建完成后在干净的 `debian:trixie` 容器中自动安装并测试启动：

```bash
./build.sh --test
```

仅对已生成的 `.deb` 重新运行容器安装与启动测试：

```bash
./build.sh --test-only
```

需要强制无缓存重建构建镜像时加上 `--no-cache`：

```bash
./build.sh --no-cache --test
```

## 在 Debian 13 宿主机安装

```bash
sudo apt install ./linux/debian/out/eventpush_*.deb
```

如需在本机运行 KDE UnifiedPush 分发器，请确保已安装并运行兼容的 UnifiedPush 分发器（如 `ntfy` 或自行构建的 `kunifiedpush-distributor`）。
