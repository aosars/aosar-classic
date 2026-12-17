# 参与 AOSAR Classic

[English](CONTRIBUTING.md) | 简体中文

提交、评审与双语同步遵循 [AOSAR 贡献规范](https://github.com/aosars/aosar/blob/main/CONTRIBUTING.zh-CN.md)。
可以用中文讨论和撰写提交说明。

## 提交前

- 遵循 [C 编码规范](docs/c-coding-standard.zh-CN.md)和 [C 注释规范](docs/c-comment-standard.zh-CN.md)。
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

[Pages](.github/workflows/pages.yml) 在拉取请求中检查文档。
仓库公开后，在 Settings → Pages 中选择 GitHub Actions，再在 `main` 上运行 Coverage。
Pages 只发布 `main` 最新提交的文档及对应的覆盖率报告。

## 发布流程

按[共享发布流程](https://github.com/aosars/aosar/blob/main/CONTRIBUTING.zh-CN.md#发布流程)
维护[英文](CHANGELOG.md)和[中文](CHANGELOG.zh-CN.md)更新日志。
[发布工作流](.github/workflows/release.yml)在 Windows 和 Linux 上额外运行 `host-release`，并发布完整双语说明。

贡献者须有权按 [Apache-2.0](LICENSE) 提交材料。厂商 SDK、MCAL 和专有源码留在仓库外。
第三方软件与 AUTOSAR 规范遵循各自许可。
