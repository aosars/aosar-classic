# 第三方声明

[English](third-party.md) | 简体中文

## 站点分发评审

[本次构建的清单](site/third-party.json)随本站及离线副本提供。
清单中的资源可按各自许可随站点分发。请保留清单及以下署名、许可和对应源码。
此结论仅涵盖清单所列版本及用途，第三方材料不纳入
AOSAR 自有代码的商业授权。版本、文件或用途改变时重新评审。

## 搜索脚本源码

搜索工作线程使用以下组件。UMD 封装随语言包提供。

- [Lunr 2.3.9](site/notices/lunr.txt) · `MIT`
- [lunr-languages 1.14.0](site/notices/lunr-languages.txt) · `MPL-1.1`
- [UMD (lunr-languages 1.14.0)](site/notices/umd.txt) · `MIT`

三个压缩脚本来自[上游语言包][languages]，本项目未修改。
可直接下载下列对应的可编辑源码，使用时另存为 JavaScript 文件。

- [中文分词](site/notices/lunr-zh-source.txt)
- [多语言支持](site/notices/lunr-multi-source.txt)
- [词干提取支持](site/notices/lunr-stemmer-support-source.txt)

## 主题与浏览器代码

Martin Donath 的主题提供编译后的脚本、样式和源映射，包含 ReactiveX 贡献者的 RxJS
及经主题压缩的 [WICG 兼容实现][focus]。AOSAR 未改动打包文件。

- [Material for MkDocs 9.8.2](site/notices/material.txt) · `MIT`
- [RxJS 7.8.2](site/notices/Apache-2.0.txt) · `Apache-2.0`
- [tslib 2.7.0](site/notices/tslib.txt) · `0BSD`
- [focus-visible 5.2.1](site/notices/focus-visible.txt) · `W3C-20150513`
- [escape-html 1.0.3](site/notices/escape-html.txt) · `MIT`
- [material-design-color 2.3.2](site/notices/material-design-color.txt) · `MIT`

clipboard 还内嵌以下四个库。前三个库与 clipboard 共用 Zeno Rocha 的 MIT 声明，
tiny-emitter 单列 Scott Corgan 的署名。

- [clipboard 2.0.11](site/notices/clipboard.txt) · `MIT`
- [good-listener 1.2.2](site/notices/clipboard.txt) · `MIT`
- [delegate 3.2.0](site/notices/clipboard.txt) · `MIT`
- [select 1.1.2](site/notices/clipboard.txt) · `MIT`
- [tiny-emitter 2.1.0](site/notices/tiny-emitter.txt) · `MIT`

## 图标

Pictogrammers 提供菜单、翻译、搜索、关闭和左右箭头。
Fonticons, Inc. 提供 [Git Alt 图标][git]，适用 [CC BY 4.0][cc]。
主题内嵌上述 SVG，AOSAR 未再修改。

- [Material Design Icons 7.4.47](site/notices/material-icons.txt) · `Apache-2.0`
- [Font Awesome Free 7.1.0](site/notices/fontawesome.txt) · `CC-BY-4.0`

## 可选覆盖率报告

报告使用 LLVM 项目的样式表。以下版本为样式核对依据。
报告中展示的项目源码仍适用其原有许可。

- [llvm-cov 18.1.8](site/notices/llvm.txt) · `Apache-2.0 WITH LLVM-exception`

[languages]: https://github.com/MihaiValentin/lunr-languages/tree/1.14.0
[focus]: https://github.com/WICG/focus-visible/tree/v5.2.1
[git]: https://fontawesome.com/icons/git-alt
[cc]: https://creativecommons.org/licenses/by/4.0/
