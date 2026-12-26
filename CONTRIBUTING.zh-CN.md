# 参与 AOSAR Classic

[English](CONTRIBUTING.md) | 简体中文

提交、评审与双语同步遵循 [AOSAR 贡献规范](https://github.com/aosars/aosar/blob/main/CONTRIBUTING.zh-CN.md)。
可以用中文讨论和撰写提交说明。

## 第三方依赖

依赖有变化时，按[共享规范](https://github.com/aosars/aosar/blob/main/dependencies/README.zh-CN.md)核对许可，
更新[本仓库登记表][register]。发布前用 `python tools/check_dependencies.py --release` 核对声明。

开发类依赖的 `review` 留空。对 `runtime`、`ship` 或 `commercial`，将内部编号换为
公开声明的 HTTPS 链接，支持站点根地址和显式端口号。主机名须使用 ASCII 字符，路径可含中文。
手动确认声明可公开访问且适用于对应版本。
匹配 GitHub 仓库根地址时忽略默认端口 `:443`，其他端口和不同的 Action 子路径仍分开处理。
同步检查器和测试后，运行 `python -B tools/test_dependencies.py`。

可选用 Ruff 格式化 Python 代码。仓库根目录的 `pyproject.toml` 将行宽设为 100 个字符。

`tests/vendor/cmock` 固定在 CMock v2.7.0。运行
`git submodule update --init --recursive` 可同时检出其 `vendor/unity` 和
`vendor/c_exception`。当前主机测试只编译其中的 Unity v2.7.0。
保留 CMock 供后续生成 Mock，现有测试不需要运行生成器。

更新 CMock 时核对两个嵌套子模块的提交，按变化更新登记表。
分发测试包时，为实际随包提供的组件保留 MIT 许可和署名。

## 提交前

- 遵循 [C 编码规范](docs/c-coding-standard.zh-CN.md)和
  [C 注释规范](docs/c-comment-standard.zh-CN.md)。
  项目自有的 `CMakeLists.txt`、`*.cmake` 和预设 JSON 每行最多 80 个字符。
- 按[快速开始](README.zh-CN.md#快速开始)运行主机测试。再运行
  `cmake --workflow --preset host-debug-det`，检查开启开发错误检测时的行为。
- 在 PR 中说明受影响的接口、配置、错误处理和验证结果。同步修改中英文文档，区分主机与目标板证据。

[覆盖率摘要](.github/workflows/coverage.yml)统计 `bsw/` 的行、分支和函数。
下载 `bsw-coverage`，打开 `index.html` 或将 `bsw.info` 导入 LCOV 查看器。

## 文档站

在 Python 3.11 虚拟环境中运行 `python -m pip install -r docs/site/requirements.txt`，
再运行 `python docs/site/build.py`。追加参数 `.build/Linux/host-coverage/report`
即可包含覆盖率报告。将 `.build/site/` 挂载到 `/aosar-classic/`。
新页面须提供中英文版本，并在 `docs/site/mkdocs.yml` 中登记导航。

[第三方声明](docs/third-party.zh-CN.md)与可编辑搜索源码随站点提供。
在双语声明页和 `docs/site/third-party.json` 中记录站点分发评审。
变更时先核对上游锁文件、内嵌代码（含 clipboard 内部组件）、源映射、图标、
许可原文、搜索源码及 LLVM 样式表，再更新摘要。构建时逐个核对语言脚本的组件和对应源码。
裁剪前检查 HTML 链接、候选图片（`srcset` 和 `imagesrcset`）、内联样式和样式表，
发现仍引用待删除的资源时停止构建。升级主题时另行核对动态加载的资源。
保留完整的 `.build/site/`，
包括本次构建的离线清单 `docs/site/third-party.json`。
如附覆盖率报告，先确认其中展示的源码允许公开。

在根目录构建后验证交付目录。搜索测试用 Node.js 20+ 运行实际工作线程，
覆盖英文、中文和混合查询。

```sh
python docs/site/check_assets.py
python -B docs/site/test_assets.py
node docs/site/test_search.mjs
```

[Pages](.github/workflows/pages.yml) 在拉取请求中检查文档。
仓库公开后，在 Settings → Pages 中选择 GitHub Actions，再在 `main` 上运行 Coverage。
Pages 只发布 `main` 最新提交的文档及对应的覆盖率报告。

## 发布流程

按[共享发布流程](https://github.com/aosars/aosar/blob/main/CONTRIBUTING.zh-CN.md#发布流程)
维护[英文](CHANGELOG.md)和[中文](CHANGELOG.zh-CN.md)更新日志。
[发布工作流](.github/workflows/release.yml)在 Windows 和 Linux 上额外测试
Release 构建，并发布完整双语说明。Linux 的 Debug 步骤在独立目录中执行
`cantp_cross_config` 和 `cantp_cross_sparse`。Debug 成功后，
Release 步骤跳过这两项。独立运行 `cmake --workflow --preset host-release`
仍包含两组 Linux 交叉构建。

## 贡献许可

按[文件许可](LICENSE)提交有权贡献的材料。Apache-2.0 文件继续按该许可贡献。
对双许可文件的补丁，说明来源及可授予的权利。维护者合入双许可版本前须核实
MPL 分发和专有再许可权限。仅按 MPL 提交的补丁不会自动获得商业再许可，
未经补充授权不得合入双许可版本。新增文件单独核权并标明 SPDX。

无需签署通用 CLA。请勿公开签署件或权属凭证。厂商 SDK、MCAL 和专有源码留在仓库外。
第三方软件与 AUTOSAR 规范遵循各自许可。

[register]: https://github.com/aosars/aosar-classic/blob/main/dependencies/registry.csv
