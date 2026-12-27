# E06AM　联动两份结果库的显示组

[25 段实录](index.html) · [测试记录](checks.txt) · [双视口逐点读数](values.csv) · [Mid 会话文件](groups.xml)

## 复核准备

打开[归档工程](../p0-e06n/domains.gmp.yaml)，将[工程场文件](../p0-e06n/domains.e)放在同目录。巡览用[模拟 odbAccess](../../tests/odb_fixture_launcher.py)只读打开两份数据，切到 Load 步 0.5 和 TEMP。工具栏的 **全部显示** 可恢复两个实例。两库每个实例均有四个六面体，沿 X 轴从左到右排列，节点标签相同。

| 来源 | 实例 | 各实例的单元标签 | 装配单元集 CENTRE | 单元类型 C3D8R |
|---|---|---|---|---|
| [视口一 A](../p0-e06ai/nodes.odb.mock.json) · [转换场](odb.e) | West-1、East-1 | 31、41、51、61 | 每侧 41、51 | 每侧 31、51 |
| [视口二 B](linked.odb.mock.json) · [转换场](linked.e) | West-1、North-1 | 31、41、71、81 | 每侧 41 | 每侧 41、81 |

本轮最重要的判据是同一个集合名在两个库里可以表示不同的成员。比较时同时核对两个视口的标题、缺口位置和单元数。两侧色标按各自可见数据变化。

## 逐段验收

| 实录 | 操作 | 应看到的结果 |
|---|---|---|
| [01～03](index.html#E06AM-01) | 文件 → 打开 A，新建视口后打开 B。返回视口一，视口 → 联动视口管理器，启用联动。选项中先全部取消，再单独勾选显示组 | 两侧均显示八格，场输出、视角与帧可保持独立。巡览将两侧相机设为相同正视方向以便比较 |
| [04](index.html#E06AM-04) | 工具 → 显示组 → 创建。选部件实例 East-1，启用高亮，再选仅显示联动视口的公共项 | 视口一出现粉色边线。筛选后只列 West-1，原选择及高亮消失，两个视口仍各有八格 |
| [05](index.html#E06AM-05) | 项目选单元，方法选单元集，输入过滤器 `*END?` 后清空 | 公共项有 CENTRE、West-1.ENDS。过滤后只剩后一项。清空过滤器不会重新显示非公共集合 |
| [06～08](index.html#E06AM-06) | 以 CENTRE 替换，添加 West-1.ENDS，移除 CENTRE | 两库格数依次为 4 与 2、6 与 4、2 与 2。最后均只剩西侧首尾两格 |
| [09～10](index.html#E06AM-09) | 与 CENTRE 异或、相交，再以公共实例 West-1 替换。关闭公共项，选 East-1 并替换 | 异或后 6 与 4，相交后 4 与 2。选 West-1 后均显示西侧四格。East-1 只在 A 存在，B 保持西侧四格，联动计数 0 / 1 |
| [11](index.html#E06AM-11) | 关闭窗口，工具栏反转，再全部显示 | 反转后 A 为 West-1，B 为 North-1。全部显示后各八格 |
| [12～15](index.html#E06AM-12) | 工具栏替换所选，点西侧 41 并完成。创建显示组，选全部并异或。恢复全部显示，从正面和背面拾取西侧上角节点 | 两侧先都只显示第二格。取反后缺口在第二格，剩七格、34 个外表面，邻格仍使用原有 40 个节点。节点拾取在两侧均命中 West-1 的 110，TEMP 为 294。反向观察后点对应角，近侧变为 104，TEMP 为 292 |
| [16～17](index.html#E06AM-16) | 全部显示，选单元标签并仅列公共实例。对 West-1 输入 `41,51`，替换，再改为 `41`。最后选单元类型 C3D8R 替换 | B 缺少 51，仍为八格。只指定 41 时两侧都变为一格。按类型替换后 A 取每侧第一、三格，B 取第二、四格 |
| [18～19](index.html#E06AM-18) | 恢复全图，公共节点集选 West-1.MID。开关高亮后替换，另存为 Mid，撤销并重做 | 高亮显示四个点。正面观察时前后点投影重合。撤销仅将 A 恢复为八格，B 仍为四点。重做后两侧都是四点 |
| [20～21](index.html#E06AM-20) | 关闭显示组联动，应用再取消。点全部显示。重新启用但排除视口二，替换为 West-1 | B 仍为四点。A 先为八格，再为西侧四格。排除后公共项开关不可用 |
| [22～23](index.html#E06AM-22) | 重新纳入视口二，全部显示。管理器绘制 Mid，编辑它并替换为所有单元，再取消编辑 | 绘制后均为四点，编辑过程中只有 A 暂时显示八格，取消后恢复双侧四点 |
| [24～25](index.html#E06AM-24) | 保存 XML，切到 B，执行 MCP 只读自测 | Mid 包含 West-1 的 125、128、131、134。两份输入未改写，当前帧、归档作业与模型版本保持一致 |

## 重复验证

从仓库根目录执行下列命令。解压总包后可单独运行最后一行。[复算脚本](../../tests/verify_linked_groups.py)直接根据两个源样例的单元连接、类型、位置和步幅重建坐标、温度及 U3。共检查 55 个视口状态、1096 条点读数与一个 XML 组。文件中阶段名末尾的 A、B 对应上表两库。

```sh
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_linked_groups GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 -B tests/verify_linked_groups.py
```

## 手册依据与边界

对照 Abaqus/CAE 2025 [联动视口](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-cnvlinkoptions.htm)、[创建和编辑显示组](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dgphlpcreate.htm)及[跨模型和多视口使用显示组](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-dgphlpmulti.htm)。

本次在 macOS 用两份模拟结果库验证，未提交求解。单击时对投影在半个设备像素内重合的节点按当前相机深度取近点。高亮只在当前视口已提取的表面和独立顶点上绘制，未显示的内部实体不会被补画。成组标签未完全匹配时跳过该视口，撤销重做各自独立，这两项仍需双端核对。模型库与结果库混合联动、部分失效的已保存组、复杂遮挡、真实 ODB、大库性能及 Windows 与 Abaqus 逐项对照仍待验。
