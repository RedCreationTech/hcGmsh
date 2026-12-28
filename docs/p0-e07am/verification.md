# E07AM 同一部件的独立切削、跨体切削与装配恢复

[逐步实录](index.html) · [输入数据](cells.json) · [回执](checks.txt) · [MCP 手册](../MCP跨AI会话使用手册.md)

此例使用三个分离圆盘。左盘钻阶梯孔，中、右盘各钻一个偏心孔，再用同一特征同时切削中、右盘。缩小两端时，检查中盘原孔始终保留，并在装配视口确认实例没有继续显示旧的部件。

## 复测顺序

| 章节 | 操作 | 判断依据 |
|---|---|---|
| [01](index.html#E07AM-01) | 用 profile 创建 ThreeDisks | 三个 R10 圆位于 X = −30、0、30 mm，三个独立闭环 |
| [02](index.html#E07AM-02) | 用 stock 沿 Z 拉伸 10 mm | 根据顶面位置绑定左、中、右体域，记录体域名称 |
| [03](index.html#E07AM-03) | 左盘顶面用 bore 切孔，再从 Z = 7 mm 的孔底用 pilot 续钻 | 续钻的直接父特征为左孔 |
| [04](index.html#E07AM-04) | 中、右盘分别用 bore 切孔 | 三个偏心孔的直接父特征都是基础拉伸 |
| [05](index.html#E07AM-05) | 中盘顶面选中、右两体，预演并提交 pair | 该特征的父项是右孔和中孔，预演不改工程 |
| [06](index.html#E07AM-06) | 装配 → 创建实例 → 选择 Fixture → 非独立 → 确定 | 记录实例编号和源部件，装配视口 X 范围为 −40 至 40 mm |
| [07](index.html#E07AM-07) | 仅预演 left | 直接失败为左孔，受影响项包含左孔与其续钻，另外两盘不受影响 |
| [08](index.html#E07AM-08) | 合并 left 和 right，仍仅确认左侧两项 | 返回两项直接失败、四个抑制编号，拒绝写入，版本及文件不变 |
| [09](index.html#E07AM-09) | 确认全部四项后缩小两端 | 中孔保留，联合切削作为单一特征被抑制。实例范围缩为 −33 至 33 mm |
| [10](index.html#E07AM-10) | 保存重开，重新取会话与写权限 | 父项关系、原体域名、实例编号及缩小后的外形保持 |
| [11](index.html#E07AM-11) | 用 restore 第一项恢复左盘，仅确认右孔及联合切削仍受影响 | 左孔与续钻自动恢复，实例范围为 −40 至 33 mm |
| [12](index.html#E07AM-12) | 用 restore 第二项恢复右盘，省略 keep_changes_for | 右孔与联合切削恢复，装配回到原尺寸，三体域均恢复原体积 |

## 定量核验

每项体积为表中数值乘以 π，单位 mm³。盲孔 R2 深 3，移除 12π。续钻和联合切削中的每个孔 R1 深 2，各移除 2π。预演检查编号和回滚，正式提交按原体域名读取体积，并确认每次只增加一个模型版本。

| 状态 | 左 | 中 | 右 |
|---|---:|---:|---:|
| 未加工 | 1000 | 1000 | 1000 |
| 完整加工 | 986 | 986 | 986 |
| 两端缩至 R3 | 90 | 988 | 90 |
| 先恢复左端 | 986 | 988 | 90 |
| 再恢复右端 | 986 | 986 | 986 |

部件更改后，模型树中的 Fixture-1 仍标记为 `Stale`，表示装配需要重新生成。这时可以核对新的几何外形，但不能据此认定分析网格或历史结果有效。本例未重新生成分析网格或提交作业。

装配检查直接读取实例来源、BREP 文件和视口中已显示实体的几何边界，边界误差限 0.15 mm。另查每份落盘网格含三个非空四面体体域。协议与几何量见测试断言和回执。

```bash
cmake --build build -j3 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
d=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_cell_history_contract \
  GMP_SCREENSHOT_DIR="$d" ./build/gmp_ise
```

参照 Abaqus/CAE [抑制父子特征](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsfeaturesuppressbtn.htm) 与 [重新生成和自动恢复](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-ftsregenbtn.htm)。这里验证的是分离体域上的指定深度直线切削及一个非独立实例。共享界面、同一体域内不同支承面的依赖、实例级切分失效、多实例约束及 [E01 第 158 项双端对照](../E01-Windows与Abaqus双端验收.md) 仍需核验。
