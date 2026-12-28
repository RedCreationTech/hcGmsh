# E07AK 让 AI 和桌面用户接力编辑同一张草图

[逐步实录](index.html) · [示例数据](handoff.json) · [回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md) · [狗骨头绘制和拉伸](../p0-e07ad/index.html)

在测试工程中启动同版桌面和 MCP，启用本机桥并允许模型编辑。每次写入补齐工程 ID、会话 ID、当前版本和唯一请求 ID。示例中的下圆、上圆分别位于 (14, −10) 和 (14, 10)，均为 R3，单位 mm。约束编号适用于本例的新草图，其他工程需先读回确认。

| 实录 | 操作 | 核验 |
|---|---|---|
| [01](index.html#E07AK-01) | 用 cae_sketch_draw 绘制 path | 50 mm 直线接 R30 四分之一圆弧，两个开口端点 |
| [02](index.html#E07AK-02) | 绘制 profile，再用 cae_sketch_edit 应用 dimensions | 两闭环、两圆心固定、两半径驱动 |
| [03](index.html#E07AK-03) | 禁止写入后尝试创建部件，再试非法角度和路径 | 请求被拒，工程版本和特征文件不变，详见测试断言 |
| [04](index.html#E07AK-04) | 给 turn 补 sketch_id，调用 cae_part_revolve | 两个半环，绕草图 Y 轴旋转 180° |
| [05](index.html#E07AK-05) | 给 sweep 补同一 sketch_id 和路径的 path_id，调用 cae_part_sweep | 两根弯杆，工程仍只有两张草图 |
| [06](index.html#E07AK-06) | 保存并双击 Rings 旋转特征下的 Shared | 在草图编辑器接手。外部修改收到 EDITOR_BUSY |
| [07](index.html#E07AK-07) | 修改上圆驱动尺寸到 R15，应用后点完成退出尺寸工具 | 上圆越过旋转轴，草稿仍可改 |
| [08](index.html#E07AK-08) | 再点完成，核对两个部件，确认重新生成 | 旋转失败，返回草图。保留 R15 草稿，草图中不叠加网格与色标，两部件仍为 R3 和 R3 |
| [09](index.html#E07AK-09) | 改为 R4，依次完成尺寸和草图，在影响确认框取消 | 留在草图，保留 R4 草稿，原工程未变 |
| [10](index.html#E07AK-10) | 再次完成并确认 | 两部件同时更新为 R3 和 R4，体域编号稳定，视口保留 Rings |
| [11](index.html#E07AK-11) | 保存重开，双击 Rails 扫掠下的 Shared | 上圆仍为 R4，取消退出编辑器 |
| [12](index.html#E07AK-12) | 重新获取会话并允许写入，用 resume 改下圆，regenerate 设为 true | 两个部件均为 R4 和 R4，逐体积核对 |

## 复核方法

每个半环的体积为 πr² × 14π。下圆和上圆沿弯道的中心线半径分别为 20、40，因此两根弯杆的体积为 πr² × (50 + 10π) 和 πr² × (50 + 20π)。比较 BREP 积分、cae_part_faces 返回的 cell_volumes 和公式，相对误差限 10⁻⁶。另查每份 MSH 中两个体域均含四面体。画面展示操作，协议拒绝和数值断言以回执、定向用例为准。

```bash
cmake --build build -j3 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
d=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_shared_editor_contract \
  GMP_SCREENSHOT_DIR="$d" ./build/gmp_ise
```

参照 Abaqus/CAE [编辑特征中的草图](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsfeatureeditbtn.htm) 和 [重新生成](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm)。共享引用确认和 MCP 编辑互斥属于 GMP-ISE，双端实机核对见 [E01 第 156 项](../E01-Windows与Abaqus双端验收.md)。本例只覆盖基础旋转失败，尚未核验混合链后继失败时保留更改和抑制范围。
