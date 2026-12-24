#import <Cocoa/Cocoa.h>
#include <cstdint>
#include <cstring>

void setMacDockIconRGBA(const uint8_t *rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0)
        return;

    @ autoreleasepool{
        const size_t bytesPerRow = static_cast<size_t>(width) * 4;
        const size_t byteCount = bytesPerRow * static_cast<size_t>(height);

        // Copy into an Obj-C-owned buffer so CGDataProvider doesn't dangle if rgba mutates.
        NSMutableData * data = [NSMutableData dataWithBytes:rgba length:byteCount];
        CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
        if (!provider)
            return;

        CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
        CGImageRef cgImage = CGImageCreate(
                       static_cast<size_t>(width),
                       static_cast<size_t>(height),
                       8,
                       32,
                       bytesPerRow,
                       colorSpace,
                       kCGBitmapByteOrder32Big | kCGImageAlphaLast,
                       provider,
                       nullptr,
                       false,
                       kCGRenderingIntentDefault);

        CGDataProviderRelease(provider);
        CGColorSpaceRelease(colorSpace);

        if (!cgImage)
            return;

        NSImage * image = [[NSImage alloc] initWithCGImage:cgImage
        size:NSMakeSize(width, height)];
        CGImageRelease(cgImage);

        if ([NSThread isMainThread]) {
            [NSApp setApplicationIconImage:image];

        }else {
            dispatch_async(dispatch_get_main_queue(), ^{
                               [NSApp setApplicationIconImage:image];

                           });

        }
    }
}