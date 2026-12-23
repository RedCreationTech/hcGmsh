# P2 第一批定向验证

以 GMP_TOUR_REAL_CLICKS=1、GMP_TOUR_STEP_FILTER=cae_p2a_ 和 GMP_PART_RECORD=1 录制。42.95 秒，859 帧，1368×804，20 fps，ffmpeg 解码通过。

- cae_p2a_models PASS。Model-A 含 210 GPa 材料和两个历史作业。复制到 Model-B，检查独立网格路径、作业数 0，编辑材料到 70 GPa 并保存，重新加载两份工程校验。原模型保留两份结果，ux_right 在 t=1 时差为 −0.0002 m。工况使用同一模型内的 CSV，首列须为 time，每份限 10000 行，单位由使用者确认，取共有时间点。[复制](copy.jpg) · [编辑](material.jpg) · [比较](comparison.jpg)
- cae_p2a_exchange PASS。显示操作提示、调节网格不透明度、从本地原生模型接口查询对象。4 条边的二维矩形 YAML 导出后预览取消，无新增对象，错误文件拦截后再成功导入并比对序列化文本。BREP 导出并导入后核对 6 个面及路径。[预览](preview.jpg) · [拦截](invalid.jpg) · [几何](brep.jpg)

仅接受当前软件可原样往返的草图 YAML。导入结果为独立 XY 草图。BREP 只保存形状，导入先引用文件，工程保存沿用项目收编逻辑。32 MiB 以内分阶段检查，取消可在确认写入之前使用，解析本身同步。MCP 查询未启用写权限，未发起网络请求。

## 补测建模回放

在“交换 → 运行脚本”中粘贴或打开本地 JSON 创建操作数组。验证默认只读时阻止执行，在测试进程允许写入后预检，材料数仍为 0。执行同一组输入后获得请求编号与模型版本 5，材料数变为 1，E 为 210 GPa，执行按钮随即禁用。测试随即关闭会话写权限。可核对[执行回执](replay.jpg)。只支持现有 cae_model_apply 允许的创建操作，不运行通用脚本。另核对模型树与模型下拉框同步显示 Model-B。

## Abaqus/CAE 2025 操作依据

- [模型操作](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dbsfilepopmenu.htm)
- [回放文件](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-dbsfilesreplay.htm)

按公开手册核对，尚未与同语言 Abaqus 实机逐项比对。视频由两条定向巡览现场录制并合并，使用 Qt 合成鼠标、控件赋值及自动夹具。[本地录像](cae-ui-tour.mp4)
