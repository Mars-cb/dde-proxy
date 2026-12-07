# dock-proxy

UOS 20 / DDE Dock 代理插件。复用 dcc-proxy 后台与 Mihomo 内核，提供系统代理开关、代理组节点卡片、延时显示、单节点及整组测速。节点测速沿用控制中心的测速网址、超时和并发设置。

依赖已安装并配置的 dcc-proxy、dde-dock-dev、Qt 5 和 DTK 5。构建：

```sh
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
ctest --test-dir build --output-on-failure
(cd build && cpack -G DEB)
```

本插件不会自行启动或重启代理后台。关闭代理时由 dcc-proxy 恢复启用前的系统代理设置。

## 安装和自动构建

每次推送 main 后，GitHub Actions 使用原生 AMD64 和 ARM64 云端 Runner 构建、测试，并在 Releases 发布预览包。匹配 CMake 版本的 `vX.Y.Z` 标签生成正式版。安装插件之前，请从 [dcc-proxy Releases](https://github.com/Mars-cb/dcc-proxy/releases) 下载并安装同架构的 dcc-proxy（最低 0.1.11）；它提供后台和内核。然后安装本项目对应架构的 deb：

```sh
sudo apt install ./dock-proxy_版本_amd64.deb
```

GitHub Release 并非 APT 软件源，所以 `apt` 不会自动从 GitHub 下载 dcc-proxy。无对应包时请先手动安装它。插件安装不会重启现有代理；任务栏重新加载后显示新版。
