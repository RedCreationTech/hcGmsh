# R14～R24 操作实录

[三卷总览](../CAE交互与MCP验收.html) · [R25～R26 补充实录](../p0-r26/index.html) · [MCP 功能与测试](../p0-mcp/index.html)

打开 [离线说明和逐项复核](index.html)，将同目录的 `CAE-R14-R24.mp4` 与 HTML 一起交付。压缩包须先解压。Git 仅保留说明、时间索引和生成脚本。离线时点击章节可阅读说明，原始证据附件需有对应的 docs 子目录。

- 11 批、14 段录制，含 16B、18B、19B。共 626 个有字幕的操作片段，含前置操作和复测，时长 53 分 10.40 秒。保留当时构建的原画面，不代表全部已在最新版重跑。
- 在搜索框输入 R24-17、扫掠或 MCP。勾选单项停播以逐条查验，复核完成后点标为已核，导出 JSON 保存进度。客户签收和 Abaqus 实机差异仍在[主清单](../CAE下一阶段Abaqus交互优化清单.md)记录。
- [时间索引](timeline.json)使用总片绝对秒，末端不含，帧率 20 fps。每段源文件校验值取自分批验收记录。总片逐条校验章节并完整解码，浏览器测试覆盖所有编号、跨章定位、播放、勾选、刷新、导出和窄屏。
- 在根目录用 Python 3、FFmpeg、Pandoc 复建。第一条需 14 段本机原视频。仅更新页面时只需第二条。

```bash
python3 tools/assemble_r14_r24.py
python3 tools/render_cae_review.py
```

## 三卷离线交付

1. 保留本卷视频。按[交互验收记录](../p0-r26/verification.md)生成两段补充视频，再按[MCP 手册](../p0-mcp/README.md)生成第三卷。
2. 在仓库根目录运行下列命令。生成器逐卷校验视频指纹，并收集页面直接引用的记录、附件和工具。仅压缩包包含视频，版本库保留网页、时间表、生成脚本及检查记录。
3. 解压 `docs/GMP-ISE-Review.zip` 后从根目录打开 `index.html`。支持 Chrome 浏览器直接离线查验。勾选保存在对应浏览器，跨机器前请导出记录。

```bash
python3 -B tools/render_cae_supplement.py
python3 -B tools/package_cae_review.py
```

本次逐卷检查了 626、81、53 个检索编号，14、4、7 个章节首帧以及播放、复核记录、导出和窄屏。要复测单卷，安装 playwright-core，设置 CHROME 为带 H.264 支持的浏览器路径。第二个参数可换成 p0-r26 或 p0-mcp。

```bash
node tests/cae_review.cjs p0-r14-r24
```

验收包未附软件本体、生产求解环境或 Abaqus。总片由历史定向实录组成，补充卷在本轮录制。片段数量包括启动、切换与复核，不能按独立功能数或签收数统计。
