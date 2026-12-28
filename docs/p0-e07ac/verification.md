# E07AC · 模块图标与 MCP 空白工程

[逐步实录](index.html) · [定向测试](checks.txt) · [跨 AI 使用手册](../MCP跨AI会话使用手册.md)

## 对照实录

1. 切换到部件、属性、装配和网格，依次查看实体拉伸、截面指派、线性阵列和局部播种。原先 36 像素宽的按钮只显示图标。鼠标停留时显示完整命令，菜单仍可用。参考 [Abaqus/CAE 网格工具箱和播种](https://docs.software.vt.edu/abaqusv2026/English/SIMACAECAERefMap/simacae-t-mgnpartbtn.htm)。
2. 在独立测试窗口新建空白工程，允许本地 MCP 编辑。调用 cae_project_save_as 保存到临时中文子目录下的 hello.gmp.yaml。读回磁盘文件，确认模型为空且工程标识不变。相同请求号原样重试会返回 replayed。
3. 换请求号再写同一路径，应收到 PROJECT_EXISTS。撤销授权、版本过期或桌面有未保存改动时，分别验证只读、版本冲突和禁止新建替换的保护。
4. 调用 cae_project_create，传 sync_gui=true 和本次会话参数。新建 blank.gmp.yaml 后复查会话和工程标识已变，写权限已关闭。用新身份执行 cae_model_read，核对 Model-1、版本 0、对象 0。空工程的工作流会提示缺少求解条件。
5. 只想新建文件时，传绝对路径即可。无需桌面桥、模板、网格或求解器。此路径由独立 stdio 进程和原生工程加载测试验证，录像展示桌面桥操作。

## 复测

在仓库根目录运行以下命令。实录中的状态栏展示定向测试在每步校验后写入的说明。

```sh
cmake --build build -j4 --target gmp_ise gmp_mcp gmp_native_session_test
ctest --test-dir build -R '^gmp_native_session$' --output-on-failure
GMP_TOUR_REAL_CLICKS=1 GMP_TOUR_STEP_FILTER=native_model_session_contract GMP_SCREENSHOT_DIR="$(mktemp -d)" ./build/gmp_ise
python3 tools/e01_package_check.py build
```

macOS 定向测试将 30 个侧栏命令字体放大至 26 像素，核对图标、名称和提示，另查顶部快捷键的图标与可见区域。Windows 待在 100%、125%、150% 和 200% 缩放下核对部件、属性、装配和网格工具栏，并用同版两个 EXE 复跑空白工程示例。尚未完成 Windows 与 Abaqus 并排验收。
