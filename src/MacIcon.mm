#import <Cocoa/Cocoa.h>
#include <cstdint>
#include <cstring>

void setMacDockIconRGBA(const uint8_t *rgba, int width, int height)
{
    @autoreleasepool {
        NSBitmapImageRep *rep = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:nil
                          pixelsWide:width
                          pixelsHigh:height
                       bitsPerSample:8
                     samplesPerPixel:4
                            hasAlpha:YES
                            isPlanar:NO
                      colorSpaceName:NSCalibratedRGBColorSpace
                         bytesPerRow:width * 4
                        bitsPerPixel:32];

        std::memcpy([rep bitmapData], rgba, static_cast<size_t>(width) * height * 4);

        NSImage *image = [[NSImage alloc] initWithSize:NSMakeSize(width, height)];
        [image addRepresentation:rep];
        [NSApp setApplicationIconImage:image];
    }
}