# P1 第三批定向验证

构建 gmp_ise 后以 GMP_TOUR_REAL_CLICKS=1、GMP_TOUR_STEP_FILTER=cae_p1c_、GMP_PART_RECORD=1 运行。69.10 秒，1382 帧，1368×804，20 fps，ffmpeg 全片解码通过。

- cae_p1c_steps PASS。载荷 12 传递后改为 24，停用、恢复、恢复传递，检查生成片段。核对输出间隔 0.25 和 right 端反力。核对主次区域交换及取消。未映射的相互作用阻止提交。[步骤](manager.jpg) · [输出](output.jpg) · [区域](contact.jpg)
- cae_p1c_jobs PASS。不完整模型提交被预检阻止，启动数为 0。切换 tests/fixtures/cae 中已有的自由和约束热膨胀算例，核对结果路径与当前模型的网格。历史曲线来自 CSV，场来自 Exodus。历史记录不能证明新作业能完成。[预检](blocked.jpg) · [记录](monitor.jpg) · [场及时程](result.jpg) · [结果树重开](reopen.jpg)
- 在结果树重新打开自由膨胀场结果。断言文件路径、时程及主变量控件可用，旧结果和可视化窗口未显示。启动时不恢复旧作业、结果、可视化和网格浮窗。

本机未确认可运行的本地求解器，未提交远端。未验证多步实际执行、接触解、变形量或探针精度。

## Abaqus/CAE 2025 操作依据

- [分析步管理](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-simanalman.htm)
- [输出传递](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-simconcoutputpropagation.htm)
- [约束](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-itnconstraint.htm)
- [作业监控](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-c-anaconcmonitor.htm)
- [结果](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-anajobmanresultsbtn.htm)

按公开手册核对，尚未与同语言 Abaqus 实机逐项比对。视频由两条定向巡览现场录制并合并，使用 Qt 合成鼠标、控件赋值及自动夹具。[本地录像](cae-ui-tour.mp4)
