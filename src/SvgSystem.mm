#include "SvgSystem.h"

#import <AppKit/AppKit.h>

#include <memory>

namespace
{

struct ReleaseContext {
    void operator()(CGContextRef context) const noexcept { CGContextRelease(context); }
};

struct ReleaseColorSpace {
    void operator()(CGColorSpaceRef space) const noexcept { CGColorSpaceRelease(space); }
};

} // namespace

QImage drawnBySystem(const QByteArray &svg, QSizeF size, QRectF area, qreal ratio)
{
    @autoreleasepool {
        NSData *const data{[NSData dataWithBytes:svg.constData() length:static_cast<NSUInteger>(svg.size())]};
        NSImage *const image{[[NSImage alloc] initWithData:data]};
        if (image == nil) {
            return {};
        }
        QImage tile{(area.size() * ratio).toSize(), QImage::Format_ARGB32_Premultiplied};
        if (tile.isNull()) {
            return {};
        }
        tile.fill(Qt::transparent);
        const std::unique_ptr<CGColorSpace, ReleaseColorSpace> space{CGColorSpaceCreateWithName(kCGColorSpaceSRGB)};
        // QImage's ARGB32 is BGRA in memory on this machine: premultiplied first, host order.
        const std::unique_ptr<CGContext, ReleaseContext> context{CGBitmapContextCreate(
            tile.bits(),
            static_cast<size_t>(tile.width()),
            static_cast<size_t>(tile.height()),
            8,
            static_cast<size_t>(tile.bytesPerLine()),
            space.get(),
            static_cast<uint32_t>(kCGImageAlphaPremultipliedFirst) | static_cast<uint32_t>(kCGBitmapByteOrder32Host)
        )};
        if (context == nullptr) {
            return {};
        }
        // Top-down, as Qt draws, and in points.
        CGContextTranslateCTM(context.get(), 0, tile.height());
        CGContextScaleCTM(context.get(), ratio, -ratio);
        NSGraphicsContext *const graphics{[NSGraphicsContext graphicsContextWithCGContext:context.get() flipped:YES]};
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:graphics];
        [image drawInRect:NSMakeRect(-area.x(), -area.y(), size.width(), size.height())
                  fromRect:NSZeroRect
                 operation:NSCompositingOperationSourceOver
                  fraction:1
            respectFlipped:YES
                     hints:nil];
        [NSGraphicsContext restoreGraphicsState];
        return tile;
    }
}
