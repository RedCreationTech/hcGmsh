# CAE 交互功能自测

[逐项对标开发与验收清单](CAE逐项对标开发与验收清单.md) · [R01 切分与 MCP 自测记录](p0-r01/verification.md) · [R01 视频](p0-r01/cae-ui-tour.mp4) · [R02 模型库与 MCP 验收记录](p0-r02/verification.md) · [R02 视频](p0-r02/cae-ui-tour.mp4)

[R03 部件与特征验收记录](p0-r03/verification.md) · [R03 本地视频](p0-r03/cae-ui-tour.mp4)

[R04 草图与 MCP 验收记录](p0-r04/verification.md) · [R04 本地视频](p0-r04/cae-ui-tour.mp4)

[R05 面上加工与 MCP 验收记录](p0-r05/verification.md) · [R05 本地视频](p0-r05/cae-ui-tour.mp4)

[R06 复杂切分与 MCP 验收记录](p0-r06/verification.md) · [R06 本地视频](p0-r06/cae-ui-tour.mp4)

[R07 区域、材料、截面与 MCP 验收记录](p0-r07/verification.md) · [R07 本地视频](p0-r07/cae-ui-tour.mp4)

[R08 装配、实例变换、阵列与 MCP 验收记录](p0-r08/verification.md) · [R08 本地视频](p0-r08/cae-ui-tour.mp4)

[R09 网格、种子、扫掠、质量与 MCP 验收记录](p0-r09/verification.md) · [R09 本地视频](p0-r09/cae-ui-tour.mp4)

[R10 分析步、载荷、边界、接触、约束与 MCP 验收记录](p0-r10/verification.md) · [R10 本地视频](p0-r10/cae-ui-tour.mp4)

[R11 作业、后处理与 MCP 验收记录](p0-r11/verification.md) · [R11 本地视频](p0-r11/cae-ui-tour.mp4)

[R12 显示组、恢复、性能及 MCP 验收](p0-r12/verification.md) · [R12 本地视频](p0-r12/cae-ui-tour.mp4)

[R13 互通、调度、宏和 MCP 复测](p0-r13/verification.md) · [R13 本地视频](p0-r13/cae-ui-tour.mp4) · [R01～R13 总片及逐秒索引](p0-r13/combined.md)

**新版复测提示**　多格式交换、作业调度、宏、MCP 请按 [R13 逐秒验收表](p0-r13/verification.md)复核。V104～108 仅代表早期受限场景。帮助、分层选择、实例隔离、取消恢复、大工程和 MCP 按 [R12 录像逐秒索引](p0-r12/verification.md)复核。作业和结果改用 [R11 秒数表](p0-r11/verification.md)，核查本地失败、终止与重提、两次远端实算、重开和跨模型单位。V087～091、V102 为旧片。分析步、幅值、边界、载荷、输出请求、接触、约束及 MCP 请按 [R10 秒数表](p0-r10/verification.md)验收，V081～086 仅为旧片记录。网格种子、扫掠、单元、质量修复和 MCP 按 [R09 秒数表](p0-r09/verification.md)验证，V053～080 对应旧总片。实例创建、平移旋转、镜像、框选、阵列与 MCP 请按 [R08 秒数表](p0-r08/verification.md)操作。V029～036 和 V092～094 仅对应旧总片。材料、轮廓、截面、区域与指派管理器请先看 [R07 秒数表](p0-r07/verification.md)。V016～028 和 V095～099 仅对应旧总片。工字梁两翼缘切分、共节点和边面切分使用 R06 逐秒表。V014～015、V021～023、V042～043 保留早期二分步骤。选面定向、拉伸、切削、布尔和失效重选请用 R05 独立秒数表。V010～013、V040～041 保留早期操作记录。R04 的折线、选区、捕捉、约束、裁剪和共享草图使用上方独立秒数表。V001～006、V104～105 仅为早期录像。下文时间对应原八章总片。R01 的单体切分已取消额外的“继续”，MCP 增加独立进程自测。R02 已替换 V100～102 的双文件切换，新增同库模型、旧工程归属与 MCP 授权测试。R03 的部件定义、特征重建与抑制恢复请按 R03 的独立秒数表验收。V008 和 V049～052 保留旧片时间，MP4 仅在本地保存。

2026-12-23 · [本地完整视频](cae-ui-self-test.mp4) · [目标与逐项验收依据](<GMP-ISE 对标 Abaqus 的 CAE 操作改造目标与任务清单.md>) · [剩余任务](CAE交互改造剩余任务清单.md)

[逐条验证手册](CAE用户交互逐条验证手册.md) · [按片段播放并记录验收](CAE交互逐条验收.html) · [客户原文逐项遗留与 Abaqus 差距](CAE客户需求遗留与Abaqus交互差距.md)

**本页是巡览记录。** 逐条手册把同一录像按字幕分成 108 段，时间精确到帧。巡览通过仅适用于所列样例。客户需求、实机对照及真实求解分别验收。

8 批共 16 条定向巡览通过。视频按操作顺序合并本轮各批应用窗口录屏，分段有独立夹具。各段使用 Qt 鼠标和键盘事件、控件参数赋值及必要的工程加载接口。未运行全量巡览或全量 CTest。每章开始位置采用视频内的精确时间。

| 起点 | 章节及实测记录 | 巡览过滤词 | 已核对的操作 |
|---|---|---|---|
| 00:00.00 | [P0 A](p0-a/verification.txt) | `part_ui_a_` | 连画、撤销、约束冲突、裁剪、工字梁拉伸、双部件重开、可视化主变量 |
| 01:00.80 | [P0 B](p0-b/verification.txt) | `part_ui_b_` | 面上开孔、平面切分、两种材料和截面、重叠处理 |
| 02:41.55 | [P0 C](p0-c/verification.txt) | `part_ui_c_` | 六实例线性阵列、上游长度改为 60 后回退、恢复为 240 并重开 |
| 04:34.70 | [P1 A](p1-a/verification.txt) | `mesh_ui_p1a_` | 反转单元 407 阻断提交，修复后复查警告单元 903 |
| 05:22.40 | [P1 B](p1-b/verification.txt) | `mesh_ui_p1b_` | 扫掠 112 个单元、共享 15 个节点，自由划分 4143 个单元 |
| 06:31.70 | [P1 C](p1-c/verification.md) | `cae_p1c_` | 传递及停用、输出、主次区域、作业预检、两份历史结果和结果树重开 |
| 07:40.80 | [P1 D](p1-d/verification.md) | `cae_p1d_` | 圆周阵列取消和重开、刚度输入、截面与轮廓手算 |
| 08:24.65 | [P2 A](p2-a/verification.md) | `cae_p2a_` | 模型复制、材料及网格隔离、工况对比、草图与 BREP 交换、MCP 创建回放 |

## 视频核验

本地视频使用 H.264、1368 × 804、20 fps，总计 10,952 帧，547.60 秒。已用 FFmpeg 全片解码，检查八个章节标记及[各段首帧](cae-ui-chapters.jpg)。P0 的旧视频已重录，录制前先进入部件模块。网格模块关闭验证后保留实体与网格边，结果树重开场结果时使用顶部主变量控件。MP4 均由 Git 忽略，仓库保留截图、测试、生成脚本与本页索引。

实际求解未启动。分析章节以已有自由膨胀和约束膨胀结果核对来源与显示，未验证重新提交、求解精度或远端调度。交互依据为手册和已有截图，仍须用 Abaqus 实机逐项复核。完整视频覆盖表内已实现流程，各任务的完整验收以剩余清单为准。

## 定向重录

以下示例仅运行 P1 第三批的两个场景。每次选择与改动直接相关的一批，使用新目录。其他章节的编码参数按表中顺序为 `A`、`B`、`C`、`P1A`、`P1B`、`P1C`、`P1D`、`P2A`。需要带 drawtext 的 FFmpeg 和 ffprobe。编码脚本默认使用 macOS 黑体，其他平台可指定 `--font`。

```bash
cmake --build build -j4 --target gmp_ise
capture=$(mktemp -d)
GMP_SCREENSHOT_DIR="$capture" GMP_TOUR_REAL_CLICKS=1 GMP_PART_RECORD=1 \
  GMP_TOUR_STEP_FILTER=cae_p1c_ ./build/gmp_ise
python3 tools/encode_part_ui_tour.py "$capture" --batch P1C
```

八段本地视频齐备后，运行 `python3 tools/compose_cae_self_test.py`。脚本核对编码参数、帧数与章节数，并在全片解码通过后替换总视频。
