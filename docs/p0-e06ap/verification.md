# E06AP　谐波动画中的显示组

[分段录像](index.html) · [模拟库输入](../p0-e06ao/complex.odb.mock.json) · [视口读数](angles.csv) · [显示组规则](groups.xml) · [只读转换结果](odb.e) · [单元节点贡献](contributions.bin) · [自测回执](checks.txt)

在同一个求解帧上逐角观察两个显示组。左图按应力区间选择单元，右图对两条节点规则取异或。两图都保留温度云图，结果选项控制退出动画后使用的静态复数形式。

## 逐段验收

| 片段 | 操作 | 预期 |
|---|---|---|
| [01～03](index.html#E06AP-01) | 只读打开，创建第二视口，在两个视口各打开一份相同的模拟库，选择 Load 步 0.5 帧和 TEMP。联动管理器只选动画，复数形式选虚部 | 两份数据源分别保留自己的选区 |
| [04～06](index.html#E06AP-04) | 右图选择 TEMP 等于 291 的节点，与 E12 在 −6.001 到 −5.999 的节点取异或，保存为 Shear。左图选择 S 的 Mises 在 3.95 到 4.45 的单元，保存并绘制 Band | 左图显示 West-1 的 31 号单元，右图只有 West-1 的 101 号节点。保存两个显示组到 XML |
| [07～09](index.html#E06AP-07) | 动画 → 谐波，暂停并回到首帧，逐帧推进到 30°、60°、90° | 0° 左图和图例清空，随后首单元和 TEMP 图例恢复。90° 右图变成 41 点，包含两个实例的独立节点 |
| [10～11](index.html#E06AP-10) | 暂停在 90°，取消动画联动再重新勾选。在结果选项中将静态形式切换到幅值，最后点完成 | 解除联动时右图回到首点，重新联动恢复 41 点。应用幅值后动画仍按 90° 筛选，点完成左图清空，右图回到首点 |
| [12～15](index.html#E06AP-12) | 从左图空组开始。动画选项中选择全周期、5 帧。播放谐波并逐帧查看，在末帧用帧选择器返回索引 3 | −180° 和 180° 一致。−90° 与 90° 左图都命中同一单元，右图分别为 1 点和 41 点。定位索引 3 恢复 90° |
| [16～17](index.html#E06AP-16) | 完成并恢复虚部，回读当前帧、作业和版本，打开交换面板自测 | 恢复初始两组选区，求解帧仍是 Load 步 0.5，作业和模型修订号保持不变 |

## 数值核对

西侧首单元的 Mises 平方随角度 θ 变化，等于 9 cos² θ + 16 sin² θ + 12 cos θ sin θ。0° 时为 9，Mises 为 3，未进入区间。±90° 时 Mises 都为 4。静态幅值为 5，超出上限。

节点工程剪切的虚部均为 6。−90° 对应正 6，只有温度条件选中首点。90° 对应负 6，全部 42 点都满足剪切条件，其中首点也满足温度条件，异或后剩 41 点。读数表逐点保存静态数组和实际绘制的 E12，可区分选区变化和投影变化。

在解压后的总包根目录用 Python 3 执行 `python3 tests/verify_harmonic_groups.py`。脚本按模拟输入复算两端各角度的成员、坐标、温度及工程剪切。源码目录可复跑以下两项。

```bash
ctest --test-dir build -R '^gmp_native_input$' --output-on-failure
out=$(mktemp -d)
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=cae_ui_e06_harmonic_groups GMP_SCREENSHOT_DIR="$out" ./build/gmp_ise
```

依据 [Abaqus 谐波动画](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-anmharmonicproduce.htm)、[复数形式](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-rescomplexform.htm) 和[显示组的结果值筛选](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dgphlpselect.htm)。逐角筛选是上述规则的组合实现，空组、联动及恢复的具体行为需双端实测。使用模拟 odbAccess 和归档作业，未发起求解。真实频域 ODB、Windows 与 Abaqus 实机、密集分区、遮挡拾取和大库播放性能待核。
