# Contributors

> 🌐 [中文](#中文) | [English](#english)

## 中文

Lumina-Artist 由 **Happy-380** 发起并维护。感谢每一位提交代码、复现问题、补充文档、
测试不同 CPU / 内存配置，以及帮助验证 GUI、WebUI 和 LoRA 训练流程的人。

### 维护者

| 贡献者 | 主要贡献 |
|---|---|
| [Happy-380](https://github.com/Happy-380) | 项目发起与维护；CPU 优先的 stable-diffusion.cpp 发行版；桌面 GUI / 训练 GUI；`.lumina` 无损容器集成；模型与适配器工作流；WebUI、图生图与文档 |

相关项目：[Lumina-Engine](https://github.com/Happy-380/Lumina-Engine)（同一维护者的
LLM 推理 / 压缩 / 训练引擎，同样采用 AGPL-3.0；与本仓库是相互独立的代码库）。

### 社区贡献者

完整名单以仓库托管平台的 Contributors 图表为准。欢迎通过 Issue / PR 参与；
如果你的名字还没有出现在这里，可以在 PR 中按以下格式追加：

```markdown
- 名字 (@handle) — 贡献摘要
```

贡献不限于代码，以下任何一项都值得记录：

- **代码 / 功能**：推理、GUI、WebUI、训练、`.lumina` 容器、模型适配器。
- **测试与验证**：不同 CPU / 内存配置下的自测、生成结果、训练回归。
- **文档与翻译**：README、中文使用指南、专题文档和中英文界面文案。
- **问题复现**：附带命令、模型、硬件和日志的高质量 issue。

### 上游与特别致谢

| 项目 / 个人 | 致谢原因 |
|---|---|
| [leejet/stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) | 上游扩散模型推理 / 训练框架（MIT） |
| [ggml-org/ggml](https://github.com/ggml-org/ggml) | 张量计算与 CPU 后端（MIT） |
| [ocornut/imgui](https://github.com/ocornut/imgui) | 桌面 GUI（MIT） |
| [Google WebP](https://developers.google.com/speed/webp) / [WebM](https://www.webmproject.org/) | WebP / WebM 编解码（BSD-3-Clause） |
| [yhirose/cpp-httplib](https://github.com/yhirose/cpp-httplib) | HTTP 服务（MIT） |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON 解析（MIT） |
| [nothings/stb](https://github.com/nothings/stb) | 图像读写与缩放（MIT / Public Domain） |
| [richgel999/miniz](https://github.com/richgel999/miniz) | DEFLATE（Public Domain / Unlicense） |
| [kkos/oniguruma](https://github.com/kkos/oniguruma) | 正则 / 分词（BSD-2-Clause） |
| [JuliaStrings/utf8proc](https://github.com/JuliaStrings/utf8proc) | Unicode 规范化（MIT + Unicode Data License） |
| [google/sentencepiece darts-clone](https://github.com/google/sentencepiece/tree/master/third_party/darts_clone) | 分词 Trie（BSD-3-Clause） |

### 说明

- 名单按首次贡献排序；如发现遗漏或希望修改署名，请提交 PR 或 issue。
- 除上游文件保留其原始版权与许可证外，本仓库的贡献默认以 [GNU AGPL-3.0](LICENSE) 发布。
- 提交前请阅读 [CONTRIBUTING.md](CONTRIBUTING.md)。
- 模型、数据集和第三方组件的许可证由各自发布者决定。

---

## English

Lumina-Artist was started and is maintained by **Happy-380**. Thanks to everyone
who contributes code, reproduces issues, improves documentation, tests different
CPU / memory configurations, or helps validate the GUI, WebUI and LoRA training
workflows.

### Maintainers

| Contributor | Main contributions |
|---|---|
| [Happy-380](https://github.com/Happy-380) | Project founder and maintainer; CPU-first stable-diffusion.cpp distribution; desktop and training GUIs; `.lumina` lossless container integration; model/adapter workflows; WebUI, img2img and documentation |

Related project: [Lumina-Engine](https://github.com/Happy-380/Lumina-Engine), a
CPU/LLM inference, compression and training engine by the same maintainer. It is
licensed under AGPL-3.0; it is a separate codebase from this repository, which
uses the same license.

### Community contributors

The complete list is maintained by the repository hosting provider's Contributors
graph. Issues and PRs are welcome; if your name is missing, add an entry in a PR:

```markdown
- Name (@handle) — contribution summary
```

Contributions are not limited to code. Any of the following is worth recording:

- **Code / features**: inference, GUI, WebUI, training, `.lumina`, model adapters.
- **Testing and validation**: self-tests, generation results and training
  regressions on different CPU / memory configurations.
- **Docs and translation**: README, Chinese user guide, topic docs and bilingual
  UI strings.
- **Issue reproduction**: high-quality issues with commands, model, hardware and
  logs.

### Upstream and special thanks

| Project / person | Why we thank them |
|---|---|
| [leejet/stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) | Upstream diffusion inference / training framework (MIT) |
| [ggml-org/ggml](https://github.com/ggml-org/ggml) | Tensor math and CPU backend (MIT) |
| [ocornut/imgui](https://github.com/ocornut/imgui) | Desktop GUI (MIT) |
| [Google WebP](https://developers.google.com/speed/webp) / [WebM](https://www.webmproject.org/) | WebP / WebM codecs (BSD-3-Clause) |
| [yhirose/cpp-httplib](https://github.com/yhirose/cpp-httplib) | HTTP server (MIT) |
| [nlohmann/json](https://github.com/nlohmann/json) | JSON parsing (MIT) |
| [nothings/stb](https://github.com/nothings/stb) | Image I/O and resizing (MIT / Public Domain) |
| [richgel999/miniz](https://github.com/richgel999/miniz) | DEFLATE (Public Domain / Unlicense) |
| [kkos/oniguruma](https://github.com/kkos/oniguruma) | Regular expressions / tokenizer (BSD-2-Clause) |
| [JuliaStrings/utf8proc](https://github.com/JuliaStrings/utf8proc) | Unicode normalization (MIT + Unicode Data License) |
| [google/sentencepiece darts-clone](https://github.com/google/sentencepiece/tree/master/third_party/darts_clone) | Tokenizer trie (BSD-3-Clause) |

### Notes

- The list is ordered by first contribution. If something is missing or you want
  your name changed, open a PR or issue.
- Except where upstream files retain their original copyright and license,
  contributions to this repository are released under the [GNU AGPL-3.0](LICENSE).
- Read [CONTRIBUTING.md](CONTRIBUTING.md) before submitting a PR.
- Models, datasets and third-party components keep their own licenses.
