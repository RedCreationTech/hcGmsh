// macOS：swizzle +[NSImage(QTExtras) imageFromQImage:] 的统一挂点。
// 背景见 include/gmp/MacCursorImageFix.h 头文件注释：Qt 6.11.1 + macOS 26
// 下 QImage::toCGImage() 对 Qt 内置位图光标（复现：WaitCursor、
// SizeBDiagCursor）在 CGImageCreate 的 colorspace 校验段野指针崩溃。
// 此处用「RGBA8888 深拷贝 + 显式 sRGB CGColorSpace」的安全实现整体替换，
// 覆盖 Qt 所有内部位图光标转换路径（工具栏把手、进度等待、拖拽等）。

#include "gmp/MacCursorImageFix.h"

#import <AppKit/AppKit.h>
#include <objc/runtime.h>

#include <QImage>
#include <QDebug>

namespace {

IMP g_original_image_from_qimage = nullptr;

// +[NSImage imageFromQImage:(const QImage *)] 的安全替换实现。
// 签名与原方法一致 (id)(id, SEL, const QImage*)。返回 autorelease 的
// NSImage（与原方法所有权语义一致；工程未启用 ARC）。
id gmp_swizzled_image_from_qimage(id self, SEL cmd, const QImage* image) {
  Q_UNUSED(self);
  Q_UNUSED(cmd);
  if (!image || image->isNull()) {
    return nil;
  }
  const QImage rgba = image->convertToFormat(QImage::Format_RGBA8888);
  const int w = rgba.width();
  const int h = rgba.height();
  const CFIndex bytes =
      static_cast<CFIndex>(qint64(rgba.bytesPerLine()) * h);
  CFMutableDataRef data = CFDataCreateMutable(kCFAllocatorDefault, bytes);
  if (!data) {
    return nil;
  }
  CFDataAppendBytes(data, reinterpret_cast<const UInt8*>(rgba.constBits()),
                    bytes);
  CGDataProviderRef provider = CGDataProviderCreateWithCFData(data);
  CFRelease(data);
  if (!provider) {
    return nil;
  }
  CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  // 内存字节序 R,G,B,A → AlphaLast + 32Big 字 packing（与端序无关）。
  CGImageRef cg = CGImageCreate(
      w, h, 8, 32, rgba.bytesPerLine(), cs,
      kCGBitmapByteOrder32Big | kCGImageAlphaLast, provider, nullptr, false,
      kCGRenderingIntentDefault);
  CGColorSpaceRelease(cs);
  CGDataProviderRelease(provider);
  if (!cg) {
    return nil;
  }
  NSImage* ns = [[NSImage alloc] initWithCGImage:cg
                                            size:NSMakeSize(w, h)];
  CGImageRelease(cg);
  if (!ns) {
    return nil;
  }
  return [ns autorelease];
}

}  // namespace

namespace gmp {

void install_mac_cursor_image_fix() {
  static bool installed = false;
  if (installed) {
    return;
  }
  installed = true;
  Method method = class_getClassMethod([NSImage class],
                                       @selector(imageFromQImage:));
  if (!method) {
    qWarning("[maccursor] NSImage +imageFromQImage: not found; "
             "swizzle skipped");
    return;
  }
  g_original_image_from_qimage = method_setImplementation(
      method, reinterpret_cast<IMP>(&gmp_swizzled_image_from_qimage));
  qWarning("[maccursor] NSImage +imageFromQImage: swizzled (safe rgba+srgb "
           "conversion)");
}

}  // namespace gmp
