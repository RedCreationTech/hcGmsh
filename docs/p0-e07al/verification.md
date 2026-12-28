# E07AL 两个部件的切削同时失败时如何处理

[逐步实录](index.html) · [输入数据](branches.json) · [测试回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

本例使用独立测试工程。两个半环和两根弯杆共用一张双圆草图，每个部件的第二个体域各有一个偏心盲孔。缩小上圆会使两个孔同时落到材料外。检查两个部件能否共同撤销、共同保留和自动恢复。

## 视频快速定位

实际录制中有五段几何重建和网格计算等待，视频仅将这些等待段加速到 8 倍。以下时间对应成片，操作、对话框和确认过程均按原速播放。

- [01:18 撤销更改](E07AL.mp4#t=78.5) 和 [01:43 保留更改](E07AL.mp4#t=103.1) 可直接比较两次失败提示。
- [02:07 重开工程](E07AL.mp4#t=127) 可检查模型树里的两处警告。
- [02:24 修复后](E07AL.mp4#t=144) 可核对模型树和视口。

## 操作与预期

| 章节 | 操作 | 核验 |
|---|---|---|
| [01](index.html#E07AL-01) | 绘制 path | 50 mm 直线接 R30 四分之一圆弧 |
| [02](index.html#E07AL-02) | 绘制 profile 并应用 dimensions | 下圆、上圆中心分别为 (14, −10)、(14, 10)，同为 R3 |
| [03](index.html#E07AL-03) | 检查只读权限、角度、路径 | 非法请求被拒绝，工程不变 |
| [04](index.html#E07AL-04) | 将截面绕 Y 轴旋转 180° | Rings 有两个半环 |
| [05](index.html#E07AL-05) | 以同一截面沿 path 扫掠 | Rails 有两根弯杆，只有两张原始草图 |
| [06](index.html#E07AL-06) | 查 Rings 上半环起点端面并应用 cut | 在局部 (2, 0) 用 R0.5 切深 1 mm |
| [07](index.html#E07AL-07) | 查 Rails 对应体域起点端面并应用 cut | 两个孔各移除 π/4 mm³。保存工程 |
| [08](index.html#E07AL-08) | MCP 预演 shrink，再只确认一个切削编号尝试提交 | 两次回执均有两个失败原因和两个抑制编号。模型版本、文件、视口及对象不变 |
| [09](index.html#E07AL-09) | 从 Rings 双击 Shared，改上圆至 R1，应用，依次完成尺寸与草图，确认重新生成，选择撤销更改 | 回到原部件，保留两孔，工程仍干净 |
| [10](index.html#E07AL-10) | 从 Rails 重做上一步，检查两条原因，选择保留更改 | 两个基本特征保持可用，仅抑制两项切削，模型版本增加一次 |
| [11](index.html#E07AL-11) | 保存重开，展开两条特征链 | 两处警告和失败原因仍在，原体域编号保持不变 |
| [12](index.html#E07AL-12) | 重新取得会话和写权限，MCP 应用 restore，省略 keep_changes_for | 每个部件各恢复一个切削编号，失败标记清除，两孔体积复原 |

## 数据复核

初始与修复后，上半环体积为 9π × 14π − π/4，上弯杆体积为 9π × (50 + 20π) − π/4。保留修改后，两者分别为 π × 14π 和 π × (50 + 20π)。下半环、下弯杆始终为 9π × 14π、9π × (50 + 10π)。单位为 mm³。按原体域名核对四个体积，相对误差限 10⁻⁶。另核对 MSH 中每个体域非空。协议和文件断言见回执及定向用例。

```bash
cmake --build build -j3 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
d=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_shared_failures_contract \
  GMP_SCREENSHOT_DIR="$d" ./build/gmp_ise
```

依据 Abaqus/CAE [重新生成](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm) 和 [抑制特征](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsfeaturesuppressbtn.htm)。桌面的“返回草图”和 MCP 精确编号确认是本软件额外提供的操作。手工抑制与父子关系另见 [E07AG](../p0-e07ag/verification.md)。同一部件多个独立失败分支、装配级依赖及 [E01 第 157 项双端对照](../E01-Windows与Abaqus双端验收.md) 仍待验证。
