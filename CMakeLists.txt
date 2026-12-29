cmake_minimum_required(VERSION 3.21)

project(gmp_ise LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

option(GMP_ENABLE_MPI "Enable MPI related features" ON)
option(GMP_ENABLE_CATALYST "Enable Catalyst in-situ" OFF)
option(GMP_ENABLE_PARAVIEW "Enable ParaView SDK" OFF)
option(GMP_ENABLE_GMSH_GUI "Enable embedded Gmsh GUI" OFF)
option(GMP_ENABLE_WSL_RUNNER "Enable WSL runner (Windows only)" OFF)
option(GMP_ENABLE_VTK_VIEWER "Enable VTK viewer" OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network Concurrent Svg)

if(GMP_ENABLE_MPI)
  find_package(MPI)
endif()

if(GMP_ENABLE_PARAVIEW OR GMP_ENABLE_CATALYST)
  find_package(ParaView REQUIRED)
endif()

if(GMP_ENABLE_VTK_VIEWER)
  # Request only the modules used by GMP-ISE. Some VTK distributions export
  # every installed module when no component list is supplied, including the
  # Python wrappers. That made the Windows executable depend on the build
  # environment's python3xx.dll although GMP-ISE does not embed Python.
  find_package(VTK REQUIRED COMPONENTS
    CommonCore
    CommonDataModel
    CommonExecutionModel
    FiltersCore
    FiltersGeneral
    FiltersGeometry
    FiltersModeling
    FiltersSources
    FiltersVerdict
    GUISupportQt
    IOExodus
    IOImage
    InteractionStyle
    InteractionWidgets
    RenderingAnnotation
    RenderingCore
    RenderingFreeType
    RenderingOpenGL2
    zlib
  )
endif()

if(GMP_ENABLE_GMSH_GUI)
  find_package(gmsh CONFIG REQUIRED)
  if(TARGET gmsh::shared)
    # conda-forge 的 gmsh 包在 INTERFACE_LINK_LIBRARIES 中残留了构建机绝对路径
    # (D:/bld/.../*.lib), 链接共享库无需传递依赖, 直接清空规避
    set_target_properties(gmsh::shared PROPERTIES INTERFACE_LINK_LIBRARIES "")
  endif()

  # --- WS0-A: OpenCASCADE 直调通道 ---
  # brew 的 cmake 配置位于 $(brew --prefix opencascade)/lib/cmake/opencascade;
  # /usr/local 在 CMake 默认搜索前缀内, 通常可直接找到。若找不到, 配置时显式加:
  #   -DOpenCASCADE_DIR="$(brew --prefix opencascade)/lib/cmake/opencascade"
  find_package(OpenCASCADE REQUIRED)

  # --- WS0-A: planegcs 约束求解器 (FetchContent) ---
  # 注: 原定的 https://github.com/FreeCAD/planegcs 已不存在 (404),
  # 改用等价的独立抽取库 marcuswu/libplanegcs (PlaneGCS from FreeCAD as a
  # standalone library)。该仓库无 release tag, 仅有 master 分支, 固定到当前
  # commit 以保证可复现。依赖 Eigen3 (brew eigen) 与 Boost graph (brew boost)。
  # 若网络拉取失败, 可回退为: git submodule add <url> external/planegcs,
  # 并改用 add_subdirectory(external/planegcs)。
  #
  # 不引入上游 CMakeLists (SOURCE_SUBDIR 指向不存在目录即跳过): 上游强制
  # add_library(SHARED) 且无任何 __declspec(dllexport) 导出宏, Windows/MSVC
  # 下 DLL 零导出 -> 不生成导入库 planegcs.lib -> LNK1181。改为自建 STATIC
  # 目标 (源文件清单同上游 CMakeLists), 也免去 Windows 打包再部署一个 DLL。
  include(FetchContent)
  FetchContent_Declare(planegcs
    GIT_REPOSITORY https://github.com/marcuswu/libplanegcs.git
    GIT_TAG        e6e749d0771a9b36604bf56a15e675d164ed4a7c # master
    SOURCE_SUBDIR  _skip_upstream_cmake_
  )
  FetchContent_MakeAvailable(planegcs)
  find_package(Eigen3 REQUIRED)
  find_package(Boost REQUIRED)  # planegcs 仅用 boost::graph, 头文件即可
  add_library(planegcs STATIC
    ${planegcs_SOURCE_DIR}/src/GCS.cpp
    ${planegcs_SOURCE_DIR}/src/Geo.cpp
    ${planegcs_SOURCE_DIR}/src/Constraints.cpp
    ${planegcs_SOURCE_DIR}/src/SubSystem.cpp
    ${planegcs_SOURCE_DIR}/src/qp_eq.cpp
  )
  target_include_directories(planegcs PUBLIC ${planegcs_SOURCE_DIR}/src)
  target_link_libraries(planegcs PUBLIC Eigen3::Eigen Boost::headers)
endif()

# ===== TASK-V02-070：CMake 模块化（编译边界对齐 v0.2 架构边界） =====
add_subdirectory(external/yaml-cpp)

# hc_core：gmp::core 纯逻辑层（ProjectDocument/PropertyBag/DependencyGraph/
# TransactionManager + 视口共享纯逻辑底座）。不链接 Qt Widgets/Gmsh/VTK/网络。
add_library(hc_core STATIC
  src/ProjectDocument.cpp include/gmp/ProjectDocument.h
  src/PropertyBag.cpp include/gmp/PropertyBag.h
  src/DependencyGraph.cpp include/gmp/DependencyGraph.h
  src/TransactionManager.cpp include/gmp/TransactionManager.h
  src/ViewportCamera.cpp include/gmp/ViewportCamera.h
  src/ViewportSelection.cpp include/gmp/ViewportSelection.h
)
target_include_directories(hc_core PUBLIC include)
target_link_libraries(hc_core PUBLIC Qt6::Core PRIVATE yaml-cpp)

# hc_simulation：MOOSE 输入生成/快照编排及可带走的元数据层
#（MooseSnapshot/MooseTemplates/PhysicalGroupManifest/ProjectSchema/
# MooseMappingRegistry/ApplicationProfile/SimClient/Env/UnitDisplay/
# ProjectStore/OperationLog）。不依赖 Widgets/Gmsh/VTK。
add_library(hc_simulation STATIC
  src/MooseInputGenerator.cpp include/gmp/MooseInputGenerator.h
  src/SnapshotService.cpp include/gmp/SnapshotService.h
  src/MooseSnapshot.cpp include/gmp/MooseSnapshot.h
  src/MooseTemplates.cpp include/gmp/MooseTemplates.h
  src/PhysicalGroupManifest.cpp include/gmp/PhysicalGroupManifest.h
  src/ProjectSchema.cpp include/gmp/ProjectSchema.h
  src/MooseMappingRegistry.cpp include/gmp/MooseMappingRegistry.h
  src/ApplicationProfile.cpp include/gmp/ApplicationProfile.h
  src/SimClient.cpp include/gmp/SimClient.h
  src/Env.cpp include/gmp/Env.h
  src/UnitDisplay.cpp include/gmp/UnitDisplay.h
  src/ProjectStore.cpp include/gmp/ProjectStore.h
  src/OperationLog.cpp include/gmp/OperationLog.h
  src/ResultData.cpp include/gmp/ResultData.h
  src/SpecimenMeshBuilder.cpp include/gmp/SpecimenMeshBuilder.h
  src/VirtualSpecimenService.cpp include/gmp/VirtualSpecimenService.h
  src/AdvancedSpecimenEngines.cpp include/gmp/AdvancedSpecimenEngines.h
  src/SpecialtyTestEngines.cpp
  src/LiveControlAndReport.cpp
  src/McpServer.cpp include/gmp/McpServer.h
  src/McpBridgeServer.cpp include/gmp/McpBridgeServer.h
)
target_include_directories(hc_simulation PUBLIC include)
target_link_libraries(hc_simulation PUBLIC hc_core Qt6::Core Qt6::Network yaml-cpp)
target_compile_definitions(hc_simulation PRIVATE
  GMP_TEMPLATE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose"
  GMP_PROFILE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose/profiles")

# hc_mesh/hc_cad：Gmsh 会话层服务（PhysicalGroupService/GmshMesher/
# AssemblyGeometryService + SketchDocument 几何数据）。gmsh 为可选依赖
#（GMP_ENABLE_GMSH_GUI 关闭时编译为守护桩，可无 gmsh 链接使用）。
add_library(hc_mesh STATIC
  src/PhysicalGroupService.cpp include/gmp/PhysicalGroupService.h
  src/GmshMesher.cpp include/gmp/GmshMesher.h
  src/AssemblyGeometryService.cpp include/gmp/AssemblyGeometryService.h
  src/SketchDocument.cpp include/gmp/SketchDocument.h
)
target_include_directories(hc_mesh PUBLIC include)
target_link_libraries(hc_mesh PUBLIC Qt6::Core yaml-cpp)
if(GMP_ENABLE_GMSH_GUI)
  target_compile_definitions(hc_mesh PRIVATE GMP_ENABLE_GMSH_GUI)
  target_link_libraries(hc_mesh PRIVATE TKernel TKMath TKBRep TKBO TKTopAlgo)
  if(TARGET gmsh::shared)
    target_link_libraries(hc_mesh PUBLIC gmsh::shared)
  endif()
endif()

# Shared desktop/MCP application commands and validation, no QWidget dependencies.
add_library(hc_workflow STATIC
  src/ModelValidator.cpp include/gmp/ModelValidator.h
  src/ThermalPrism.cpp include/gmp/ThermalPrism.h
  src/InputWorkflow.cpp include/gmp/InputWorkflow.h
  src/ModelSession.cpp include/gmp/ModelSession.h
)
target_link_libraries(hc_workflow PUBLIC hc_simulation)

add_executable(gmp_ise
  src/main.cpp
  resources/icons.qrc
  # QtAwesome (vendored, external/QtAwesome/GMP_VENDORED.md): FA7 Free 字体 qrc + 源
  external/QtAwesome/QtAwesome/QtAwesomeFree.qrc
  external/QtAwesome/QtAwesome/QtAwesome.cpp
  external/QtAwesome/QtAwesome/QtAwesomeAnim.cpp
  src/MainWindow.cpp
  src/NativeModelRpc.cpp
  tests/native_model_tour.cpp
  tests/native_prism_tour.cpp
  tests/part_ui_tour.cpp
  src/ModelTreeAdapter.cpp
  include/gmp/ModelTreeAdapter.h
  src/StageLeftToolbar.cpp
  include/gmp/StageLeftToolbar.h
  src/GmshPanel.cpp
  src/SketchInteraction.cpp
  src/PartWorkflow.cpp
  src/PartOperations.cpp
  src/SectionTorsion.cpp
  src/AssemblyWorkflow.cpp
  src/MeshVerification.cpp
  src/CaeWorkspace.cpp
  src/ContactSeparation.cpp
  src/CaeAnimation.cpp
  src/CaeXYHistory.cpp
  src/CaeFieldToolbar.cpp
  src/CaeSessionAxes.cpp
  src/CaeAxesManager.cpp
  src/CaeCloseOdb.cpp
  src/CaeResultGroups.cpp
  src/CaeGroupPicker.cpp
  src/CaeResultValue.cpp
  src/CaeShellProbe.cpp
  src/CaeSymbolPlot.cpp
  src/CaeTensorSymbols.cpp
  src/CaeShapePlot.cpp
  src/CaeMaterialPlot.cpp
  src/CaeSectionPoints.cpp
  src/CaeElementProbe.cpp
  src/CaeScalePlot.cpp
  src/CaeComplexField.cpp
  src/CaeMovingFrame.cpp
  src/CaeFrameSelection.cpp
  src/CaeOdbReader.cpp
  resources/odb.qrc
  src/CaeXYWorkspace.cpp
  src/CaeXYOperation.cpp
  src/CaeXYProcessing.cpp
  src/CaeXYFilter.cpp
  src/CaeXYExpressionDialog.cpp
  tests/cae_workspace_tour.cpp
  src/MeshControls.cpp
  tests/mesh_controls_tour.cpp
  tests/mesh_verification_tour.cpp
  src/SketchPanel.cpp
  include/gmp/SketchPanel.h
  src/MachiningProfile.h
  src/InstancePartition.h
  src/L10n.cpp
  src/MoosePanel.cpp
  src/SketchViewport.cpp
  include/gmp/SketchViewport.h
  src/MeshViewport.cpp
  include/gmp/MeshViewport.h
  src/ResultViewport.cpp
  include/gmp/ResultViewport.h
  src/ResultsWidgets.cpp
  include/gmp/ResultsWidgets.h
  src/ArtifactDialog.cpp
  include/gmp/MooseTemplates.h
  include/gmp/MooseSnapshot.h
  include/gmp/ArtifactDialog.h
  src/VtkViewer.cpp
  src/PropertyEditor.cpp
  src/FloatingPropertyForm.cpp
  include/gmp/FloatingPropertyForm.h
  src/LocalRunner.cpp
  src/ComboPopupFix.cpp
  src/ProcessRunner.cpp
  src/RemoteRunner.cpp
  src/RunnerFactory.cpp
  src/WslRunner.cpp
  src/ProcessRunner.h
  src/IconFactory.cpp
  include/gmp/IconFactory.h
  src/VtkOutputLog.cpp
  include/gmp/VtkOutputLog.h
  include/gmp/Runner.h
  include/gmp/L10n.h
  include/gmp/MainWindow.h
  include/gmp/GmshPanel.h
  include/gmp/MoosePanel.h
  include/gmp/VtkViewer.h
  include/gmp/PropertyEditor.h
)

target_include_directories(gmp_ise PRIVATE include
  external/QtAwesome/QtAwesome)
target_link_libraries(gmp_ise PRIVATE hc_workflow hc_mesh Qt6::Widgets Qt6::Network Qt6::Concurrent Qt6::Svg)

if(MSVC)
  # CaeWorkspace.cpp exceeds the standard COFF section limit in Release (C1128).
  target_compile_options(gmp_ise PRIVATE /bigobj)
endif()

# macOS：原生标题栏双击修复（NSWindow -zoom: swizzle，见
# include/gmp/MacWindowZoomFix.h）与内置位图光标转 NSImage 崩溃修复
#（+[NSImage imageFromQImage:] swizzle，见 include/gmp/MacCursorImageFix.h）。
# 非 Apple 平台头文件提供空实现。
if(APPLE)
  enable_language(OBJCXX)
  set(CMAKE_OBJCXX_STANDARD 17)
  target_sources(gmp_ise PRIVATE src/MacWindowZoomFix.mm
                                 include/gmp/MacWindowZoomFix.h
                                 src/MacCursorImageFix.mm
                                 include/gmp/MacCursorImageFix.h)
  target_link_libraries(gmp_ise PRIVATE "-framework AppKit")
endif()

# ===== 软件内用户手册（doc/ref/软件内用户手册设计.md，地基步） =====
# Qt Help 库缺失时手册窗口退化为占位页，构建继续。
find_package(Qt6 QUIET COMPONENTS Help)
if(TARGET Qt6::Help)
  target_link_libraries(gmp_ise PRIVATE Qt6::Help)
  target_compile_definitions(gmp_ise PRIVATE GMP_ENABLE_QT_HELP)
else()
  message(WARNING "未找到 Qt6 Help：用户手册工作窗将显示占位内容（构建继续）")
endif()

# 手册 qch：md -> HTML -> qhelpgenerator。用独立目标 + add_dependencies 保证
# qch 先于 gmp_ise 的编译（含 manual.qrc 的 rcc）生成；找不到
# qhelpgenerator 时脚本只警告并产出空占位 qch，构建不失败。
find_package(Python3 COMPONENTS Interpreter QUIET)
set(GMP_MANUAL_QCH "${CMAKE_CURRENT_BINARY_DIR}/manual/gmp-manual.qch")
if(Python3_Interpreter_FOUND)
  file(GLOB GMP_MANUAL_MD CONFIGURE_DEPENDS
       "${CMAKE_CURRENT_SOURCE_DIR}/doc/manual/src/*.md")
  file(GLOB GMP_MANUAL_IMAGES CONFIGURE_DEPENDS
       "${CMAKE_CURRENT_SOURCE_DIR}/doc/manual/images/*.png"
       "${CMAKE_CURRENT_SOURCE_DIR}/docs/p0-r*/*.jpg")
  add_custom_command(
    OUTPUT "${GMP_MANUAL_QCH}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_manual.py"
            --root "${CMAKE_CURRENT_SOURCE_DIR}"
            --out "${CMAKE_CURRENT_BINARY_DIR}/manual"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_manual.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/doc/manual/手册目录.json"
            ${GMP_MANUAL_MD}
            ${GMP_MANUAL_IMAGES}
    COMMENT "构建软件内用户手册（Markdown -> qch）"
    VERBATIM)
  add_custom_target(gmp_manual_qch DEPENDS "${GMP_MANUAL_QCH}")
  add_dependencies(gmp_ise gmp_manual_qch)
  find_program(GMP_QHELPGENERATOR_EXECUTABLE NAMES qhelpgenerator
    HINTS "$ENV{QT_BIN_DIR}"
    PATHS /usr/local/opt/qttools/share/qt/libexec
          /opt/homebrew/opt/qttools/share/qt/libexec)
  if(NOT GMP_QHELPGENERATOR_EXECUTABLE)
    message(WARNING "未找到 qhelpgenerator（可设 QT_BIN_DIR 指向 Qt bin）："
                    "手册 qch 将为空占位，窗口显示降级提示（构建继续）")
  endif()
else()
  message(WARNING "未找到 python3：跳过用户手册构建，使用空占位 qch")
  file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/manual")
  if(NOT EXISTS "${GMP_MANUAL_QCH}")
    file(WRITE "${GMP_MANUAL_QCH}" "")
  endif()
endif()
# manual.qrc 生成到构建目录并以构建目录相对路径引用 qch（不依赖构建目录
# 名；Windows CI 使用 build-windows/）。AUTORCC 从构建目录侧加载。
configure_file(resources/manual.qrc
               "${CMAKE_CURRENT_BINARY_DIR}/gmp-manual.qrc" @ONLY)
target_sources(gmp_ise PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/gmp-manual.qrc")

# TASK-E2E-10: MOOSE 模板库根目录（templates/moose/），运行期可被
# GMP_MOOSE_TEMPLATES 环境变量覆盖
target_compile_definitions(gmp_ise PRIVATE
  GMP_TEMPLATE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose"
  GMP_PROFILE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose/profiles")


if(GMP_ENABLE_GMSH_GUI)
  target_compile_definitions(gmp_ise PRIVATE GMP_ENABLE_GMSH_GUI)
  target_sources(gmp_ise PRIVATE src/OccBridge.cpp include/gmp/OccBridge.h)
  # SketchSolver 依赖 planegcs 头文件 (见下方 include_directories), 一并归入此块
  target_sources(gmp_ise PRIVATE src/SketchSolver.cpp include/gmp/SketchSolver.h)
  if(TARGET gmsh::shared)
    target_link_libraries(gmp_ise PRIVATE gmsh::shared)
  endif()
  # WS0-A: OCC 直调链接 TK 系列目标 (由 OpenCASCADEConfig 导出);
  # TKOffset 提供 BRepOffsetAPI_ThruSections, 其余传递依赖由目标自动带出
  target_link_libraries(gmp_ise PRIVATE
    TKernel TKMath TKBRep TKPrim TKBO TKTopAlgo TKGeomAlgo TKFillet TKOffset TKMesh)
  if(TARGET TKDESTEP)
    target_link_libraries(gmp_ise PRIVATE TKDESTEP TKDEIGES TKShHealing)
  else()
    target_link_libraries(gmp_ise PRIVATE TKSTEP TKIGES TKShHealing)
  endif()
  # WS0-A: planegcs (上方自建的 STATIC 目标, PUBLIC 传递头文件目录)
  target_link_libraries(gmp_ise PRIVATE planegcs)
endif()

if(GMP_ENABLE_VTK_VIEWER)
  target_compile_definitions(gmp_ise PRIVATE GMP_ENABLE_VTK_VIEWER)
  target_link_libraries(gmp_ise PRIVATE ${VTK_LIBRARIES})
  if(VTK_VERSION VERSION_GREATER_EQUAL "9.0")
    vtk_module_autoinit(TARGETS gmp_ise MODULES ${VTK_LIBRARIES})
  endif()
endif()

# Phase 0 自测程序：验证 ApplicationProfile、MooseMappingRegistry、PhysicalGroupManifest、Snapshot v2、提交清单
add_executable(gmp_ise_phase0_test tests/test_phase0.cpp)
target_include_directories(gmp_ise_phase0_test PRIVATE include)
target_link_libraries(gmp_ise_phase0_test PRIVATE hc_simulation hc_mesh Qt6::Core Qt6::Network)
target_compile_definitions(gmp_ise_phase0_test PRIVATE
  GMP_TEMPLATE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose"
  GMP_PROFILE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose/profiles")

enable_testing()
if(GMP_ENABLE_VTK_VIEWER)
  add_executable(gmp_contact_gap_test tests/test_contact_gap.cpp)
  target_include_directories(gmp_contact_gap_test PRIVATE src)
  target_link_libraries(gmp_contact_gap_test PRIVATE Qt6::Core VTK::CommonDataModel)
  add_test(NAME gmp_contact_gap COMMAND gmp_contact_gap_test)
endif()
if(GMP_ENABLE_GMSH_GUI AND TARGET gmsh::shared)
  add_executable(gmp_hex_jacobian_test tests/test_hex_jacobian.cpp)
  target_include_directories(gmp_hex_jacobian_test PRIVATE src)
  target_link_libraries(gmp_hex_jacobian_test PRIVATE gmsh::shared)
  add_test(NAME gmp_hex_jacobian COMMAND gmp_hex_jacobian_test)
endif()

add_executable(gmp_native_input_test tests/test_native_input.cpp src/CaeXYOperation.cpp src/CaeXYProcessing.cpp src/CaeXYFilter.cpp)
target_link_libraries(gmp_native_input_test PRIVATE hc_workflow)
add_test(NAME gmp_native_input COMMAND gmp_native_input_test)
set_tests_properties(gmp_native_input PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(gmp_native_session_test tests/test_native_session.cpp)
target_link_libraries(gmp_native_session_test PRIVATE hc_workflow)
add_test(NAME gmp_native_session COMMAND gmp_native_session_test)
set_tests_properties(gmp_native_session PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

add_test(NAME gmp_sketch_profile COMMAND gmp_ise_phase0_test --sketch-profile)
add_test(NAME gmp_project_store COMMAND gmp_ise_phase0_test --project-store)
set_tests_properties(gmp_project_store PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME gmp_ise_phase0 COMMAND gmp_ise_phase0_test)
set_tests_properties(gmp_ise_phase0 PROPERTIES
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

# Job-monitor values may be JSON null; verify display formatting without a GUI.
add_executable(gmp_job_progress_test tests/test_job_progress.cpp)
target_include_directories(gmp_job_progress_test PRIVATE include)
target_link_libraries(gmp_job_progress_test PRIVATE Qt6::Core)
add_test(NAME gmp_job_progress COMMAND gmp_job_progress_test)

# 独立双模 MCP 服务可执行文件（支持 stdio 与 Streamable HTTP，无 GUI 依赖）。
add_executable(gmp_mcp src/mcp_main.cpp)
# The native prism tour launches the actual stdio executable.
add_dependencies(gmp_ise gmp_mcp)
target_include_directories(gmp_mcp PRIVATE include)
target_link_libraries(gmp_mcp PRIVATE hc_simulation hc_mesh Qt6::Core Qt6::Network)
target_compile_definitions(gmp_mcp PRIVATE
  GMP_TEMPLATE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose"
  GMP_PROFILE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose/profiles")

# MCP 试样仿真引擎、5 类参数化试样网格、协议与 Live Bridge 闭环单元测试。
add_executable(gmp_mcp_specimen_test tests/test_mcp_specimen.cpp)
target_include_directories(gmp_mcp_specimen_test PRIVATE include)
target_link_libraries(gmp_mcp_specimen_test PRIVATE hc_simulation hc_mesh Qt6::Core Qt6::Network)
target_compile_definitions(gmp_mcp_specimen_test PRIVATE
  GMP_TEMPLATE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose"
  GMP_PROFILE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/templates/moose/profiles")
add_test(NAME gmp_mcp_specimen COMMAND gmp_mcp_specimen_test)
set_tests_properties(gmp_mcp_specimen PROPERTIES
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")

# inp2msh_mini：Abaqus inp -> gmsh msh 参考转换器（tools/inp2msh.py，纯 Python
# 标准库）定向用例。夹具 tests/fixtures/abaqus_stack_mini.inp 覆盖零件/实例
# 平移+绕轴旋转（Rodrigues）/generate+显式 nset/ELEMENT 面（S1/S2/S3）/Tie/
# Contact Pair/MPC BEAM/Spring+SPRINGA/Boundary+Amplitude；断言脚本
# tests/check_inp2msh_mini.py 先运行转换器，再对夹具注释中的手算期望断言
# （节点合并/变换/detJ/物理组/弹簧链 pivot）。Python3 在上方手册构建处已
# find_package，此处复用；找不到时跳过（构建继续），同手册降级策略。
if(Python3_Interpreter_FOUND)
  add_test(NAME concrete_wave0
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_wave0.py")
  add_test(NAME concrete_wave1
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_wave1.py")
  add_test(NAME concrete_wave2
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_wave2.py")
  add_test(NAME concrete_wave3
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_wave3.py")
  add_test(NAME concrete_wave4
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_wave4.py")
  add_test(NAME inp2msh_mini
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_inp2msh_mini.py"
            "${CMAKE_CURRENT_BINARY_DIR}/inp2msh_mini")
  set_tests_properties(inp2msh_mini PROPERTIES
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
else()
  message(WARNING "未找到 python3：跳过 inp2msh_mini 定向用例（Abaqus inp->gmsh 转换器）")
endif()
