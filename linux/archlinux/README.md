# EventPush 的 Arch Linux 包

在 x86_64 的 Arch Linux 上安装 `base-devel`，然后以普通用户身份从仓库根目录运行以下命令。

```bash
cd linux/archlinux
makepkg -sc
```

`makepkg` 直接编译上一级 `linux/` 下的当前源码，包括尚未提交的修改。它会安装缺少的依赖、运行测试并生成 `eventpush-*.pkg.tar.zst`。默认输出目录是当前目录。

构建并安装可使用 `makepkg -sci`。重新构建同一版本时加上 `-f`。升级客户端版本时同步更新 `PKGBUILD` 的 `pkgver` 并将 `pkgrel` 重置为 1。同一版本重新发包时递增 `pkgrel`。

软件包将程序安装到 `/usr/bin/eventpush`。如果此前安装到了 `~/.local`，用户目录中的同名程序、桌面入口和 D-Bus 服务可能优先启动旧版。切换到系统包前，请先退出旧版并检查这些入口。
