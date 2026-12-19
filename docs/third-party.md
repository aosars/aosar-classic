# Third-party notices

English | [简体中文](third-party.zh-CN.md)

## Site distribution review

The [inventory for this build](site/third-party.json) accompanies the site
and its offline copy. The listed assets may be distributed with both under
their respective licenses. Keep the inventory, credits, licenses and
matching sources below. This decision covers only the listed
versions and use. Commercial grants for AOSAR code exclude third-party
material. Review changes to files, versions or use before distribution.

## Search source code

The worker uses the following components. The language package includes
the UMD wrapper.

- [Lunr 2.3.9](site/notices/lunr.txt) · `MIT`
- [lunr-languages 1.14.0](site/notices/lunr-languages.txt) · `MPL-1.1`
- [UMD (lunr-languages 1.14.0)](site/notices/umd.txt) · `MIT`

The three minified scripts come unchanged from the [language package][languages].
Download the matching editable sources here and save them as JavaScript.

- [Chinese tokenizer](site/notices/lunr-zh-source.txt)
- [Multilingual support](site/notices/lunr-multi-source.txt)
- [Stemmer support](site/notices/lunr-stemmer-support-source.txt)

## Theme and browser code

Martin Donath's theme supplies scripts, styles and source maps, including RxJS
by the ReactiveX contributors and the minified [WICG polyfill][focus].
AOSAR leaves the bundles unchanged.

- [Material for MkDocs 9.8.2](site/notices/material.txt) · `MIT`
- [RxJS 7.8.2](site/notices/Apache-2.0.txt) · `Apache-2.0`
- [tslib 2.7.0](site/notices/tslib.txt) · `0BSD`
- [focus-visible 5.2.1](site/notices/focus-visible.txt) · `W3C-20150513`
- [escape-html 1.0.3](site/notices/escape-html.txt) · `MIT`
- [material-design-color 2.3.2](site/notices/material-design-color.txt) · `MIT`

clipboard embeds the four libraries listed below it. The first three share
Zeno Rocha's MIT notice with clipboard. The tiny-emitter notice credits
Scott Corgan separately.

- [clipboard 2.0.11](site/notices/clipboard.txt) · `MIT`
- [good-listener 1.2.2](site/notices/clipboard.txt) · `MIT`
- [delegate 3.2.0](site/notices/clipboard.txt) · `MIT`
- [select 1.1.2](site/notices/clipboard.txt) · `MIT`
- [tiny-emitter 2.1.0](site/notices/tiny-emitter.txt) · `MIT`

## Icons

Pictogrammers supplies the menu, translate, magnify, close and arrow icons.
Fonticons, Inc. supplies [Git Alt][git] under [CC BY 4.0][cc]. The theme
embeds the SVGs. AOSAR makes no further changes.

- [Material Design Icons 7.4.47](site/notices/material-icons.txt) · `Apache-2.0`
- [Font Awesome Free 7.1.0](site/notices/fontawesome.txt) · `CC-BY-4.0`

## Optional coverage report

The report uses the LLVM Project stylesheet. The version below identifies
the reference for that stylesheet. Project code shown in the report keeps
its original terms.

- [llvm-cov 18.1.8](site/notices/llvm.txt) · `Apache-2.0 WITH LLVM-exception`

[languages]: https://github.com/MihaiValentin/lunr-languages/tree/1.14.0
[focus]: https://github.com/WICG/focus-visible/tree/v5.2.1
[git]: https://fontawesome.com/icons/git-alt
[cc]: https://creativecommons.org/licenses/by/4.0/
