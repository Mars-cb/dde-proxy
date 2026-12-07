# dde-proxy

UOS 20 控制中心代理模块与任务栏代理插件，使用同一仓库、分别构建和安装两个 Debian 包：

- `dcc-proxy`：控制中心模块、后台和 Mihomo 内核。
- `dock-proxy`：任务栏插件，依赖 `dcc-proxy`。

本地构建请参见各组件的 README。CI 在每次提交后分别为 amd64 和 arm64 构建两个安装包，验证通过后发布 Release。先安装 `dcc-proxy`，再安装 `dock-proxy`。

控制中心模块的 DConfig 路径是 `org.deepin.dde.proxy/org.deepin.dde.proxy`，布尔键 `showModule` 默认为 `true`；设置为 `false` 后实时隐藏模块。代理运行时隐藏模块会保留运行状态，并启用下次登录自动启动。
