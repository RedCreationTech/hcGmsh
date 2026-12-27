# E06K　XY 低通滤波与降采样

[分章实录](index.html) · [逐点数据](filter.csv) · [定向测试和 MCP](checks.txt) · [双端验收第 76 项](../E01-Windows与Abaqus双端验收.md)

## 从采样间隔判断混叠

用 Thermal / Run [归档历史](../p0-e05b/history.csv)的七个时间点构造测试信号。只有 U 来自求解，其他曲线是为验证滤波而合成的无量纲数据。Mix 含 0.5 Hz 的主信号和 7.5 Hz 的干扰，采样率 32 Hz。若直接每四点取一点，新的采样率只有 8 Hz，干扰会折回 0.5 Hz 并抵消部分主信号。第 2.5 秒直接抽点得到 0.6，先滤波再抽点应接近 1。

## 桌面操作

1. 在作业管理器打开 Thermal / Run，创建第二视口。打开结果 → 历史输出，筛选 ux_right 并原样另存为 U。
2. 工具 → XY 数据 → 创建 → 对 XY 数据进行运算 → 继续。将下表各表达式依次另存。点击滤波运算符后选中数据并点添加到表达式，在逗号后输入参数。悬停运算符可查参数名。实录由 Qt 巡览点击控件，较长表达式和附加多选由程序填入。
3. 先输入 `butterworthFilter("Mix",16)`，绘制表达式应提示截止频率上限。将截止频率改为 2，指定四阶和两端反向镜像，再预览并另存为 BW。错误不应生成临时曲线或修改原数据。
4. 退出运算窗口，在 XY 数据管理器叠加 Mix、BW、Lag，观察单程峰值延迟。再绘制 TypeI、TypeII、Sine、CFC，查看边界差异。最后只绘制 Mix 和 Thin，核对 193 点降为 49 点、间隔 0.125 秒及第 2.5 秒的值。

| 名称 | 运算表达式 |
|---|---|
| T | `interpolate(integrate("U"*0+1),1/32,LINEAR)` |
| Clean | `sin(3.141592653589793*"T")` |
| Mix | `"Clean"+0.4*sin(15*3.141592653589793*"T")` |
| BW | `butterworthFilter("Mix",2,4,REVERSE_MIRROR,REVERSE_MIRROR)` |
| Lag | `butterworthFilter("Mix",2,4,backwardPass=False)` |
| TypeI | `chebyshev1Filter("Mix",2,0.2,filterOrder=4)` |
| TypeII | `chebyshev2Filter("Mix",2,0.03,filterOrder=4)` |
| Sine | `sineButterworthFilter("Mix",2,startCondition=MIRROR,endCondition=MIRROR)` |
| CFC | `sae60Filter("Mix",0.02)` |
| Thin | `decimateFilter("Mix",4)` |

## 手册依据和差异记录

- [巴特沃斯](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypopbutterworthfilter.htm)与[切比雪夫](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypopchebyshevfilter.htm)默认二阶、首尾常数延拓、正反两程。可选 ZERO、MIRROR、REVERSE_MIRROR、TANGENTIAL。单程忽略末端条件。两类纹波分别按[传递函数说明](https://docs.software.vt.edu/abaqusv2025/English/SIMACAEOUTRefMap/simaout-c-dboutput-filter.htm)取正的 ε 和 0 到 1 之间的 1/A。
- [SAE](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypopsaefilter.htm)通用型直接填截止频率，60、100、180、600、1000 类将比例因子分别乘 100、165、300、1000、1650。例中 0.02 仅用于产生 2 Hz 对照。这里验证的是软件运算，未进行 SAE 标准认证。
- [正弦巴特沃斯](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypopsbfilter.htm)默认六阶，本机按正弦频率比设计。未给采样频率时采用最小原间隔，显式 samplingFrequency 使用其两倍的倒数作为间隔。各型不等间距输入先重采样，默认二次拉格朗日插值，也支持线性和指定端部斜率的三次样条。
- [降采样](https://docs.software.vt.edu/abaqusv2025/English/SIMACAECAERefMap/simacae-t-xypopdecimatefilter.htm)先低通。截止频率为新采样率除以 cutoffFactor，默认 3。本机选用四阶双程巴特沃斯。边界延拓长度取三个截止周期与三倍阶数的较大值，最多延拓原数据长度减一点。阶数限制为 2～20 的偶数。滤波系数、阶数上限、边界预充、采样默认值及不同采样率的首尾读数均待 Windows 和 Abaqus 双端复核。

## 复测范围

定向 CTest 用 `ctest --test-dir build -R '^gmp_native_input$' --output-on-failure`。界面用 `GMP_TOUR_STEP_FILTER=cae_ui_e06_filter`。解压含视频的验收包，从根目录运行 `python3 tests/verify_xy_filter.py`，需要 ffmpeg。实录使用作业引用归档，模型树会提示建模项缺失。MCP 只读检查原始作业、帧数和版本，滤波曲线保存在本次 GUI 会话中。未提交计算作业。
