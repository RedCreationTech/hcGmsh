# P1 第四批定向验证

构建 gmp_ise，以 GMP_TOUR_REAL_CLICKS=1、GMP_TOUR_STEP_FILTER=cae_p1d_、GMP_PART_RECORD=1 录制，43.85 秒，877 帧，1368×804，20 fps，ffmpeg 解码通过。

- cae_p1d_pattern PASS。实际 BREP 长方体的实例偏移 40，视口选择，全周数量含原件。半周反转取消后仅 1 个，确认整圆后检查三个新增实例坐标及重开后 4 个渲染对象。[预览](radial.jpg) · [重开](reopen.jpg)
- cae_p1d_profiles PASS。关联均质实体和材料，梁类别禁止继续。正交材料拒绝非正定输入，再按 [MOOSE symmetric9 顺序](https://mooseframework.inl.gov/source/materials/ComputeElasticityTensor.html)核对 9 个字段。未实算。矩形 20×10 的面积为 200，形心惯性矩为 1666.67、6666.67。外径 20、厚 2 的管面积为 36π，厚 11 被拒。工字形保存重读。测试使用独立轮廓目录。[刚度校验](stiffness.jpg) · [矩形](rectangle.jpg) · [工字形](beam.jpg)

轮廓库含矩形、实心圆、圆管、等厚箱形、工字形、槽钢和角钢。只显示形心轴，转角用于图形预览，非圆截面不提供未校核的扭转常数。

## Abaqus/CAE 2025 操作依据

- [圆周阵列](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-asmradialpatternbtn.htm)
- [截面轮廓](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-m-PrpSectionProfiles-sb.htm)

按公开手册核对，尚未与同语言 Abaqus 实机逐项比对。视频由两条定向巡览现场录制并合并，使用 Qt 合成鼠标、控件赋值及自动夹具。[本地录像](cae-ui-tour.mp4)
