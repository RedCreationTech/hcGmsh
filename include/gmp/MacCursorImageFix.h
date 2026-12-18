#pragma once

// macOS 光标位图转换崩溃修复挂点：运行时 swizzle NSImage(QTExtras) 的
// +imageFromQImage:（libqcocoa 内部把 QImage 光标转 NSImage 的统一入口）。
// 历史：Qt 6.11.1 + macOS 26 下，部分内置 CursorShape 的位图（复现到
// Qt::WaitCursor=3、Qt::SizeBDiagCursor=9）走 QImage::toCGImage() 时在
// CGImageCreate → valid_image_colorspace 段内 colorspace 对象失效
// （objc_msgSend 野指针 SIGSEGV）。触发路径不限于代码显式 setCursor——
// QToolBar 把手悬停（QToolBar::event → setCursor）、QProgressDialog 的
// WaitCursor、拖拽光标等任意 Qt 内部合成位图光标都可能命中，事件过滤
// 无法穷举，故在唯一转换入口做防御替换：
//   深拷贝 RGBA8888 + 显式 sRGB CGColorSpace 构造 CGImage，绕开 toCGImage。
// 非 Apple 平台为内联空实现，调用点无需宏保护。

#ifdef __APPLE__

namespace gmp {

// swizzle +[NSImage imageFromQImage:]（全局一次，幂等）。目标方法不存在
// （Qt 版本差异）时告警并跳过，不影响启动。须在 QApplication 构造后调用
// （main.cpp，紧随 install_mac_window_zoom_fix）。
void install_mac_cursor_image_fix();

}  // namespace gmp

#else

namespace gmp {

inline void install_mac_cursor_image_fix() {}

}  // namespace gmp

#endif
