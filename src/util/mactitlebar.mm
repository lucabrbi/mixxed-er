#include "util/mactitlebar.h"

#include <QWidget>

#import <AppKit/AppKit.h>

void blendTitleBar(QWidget* pWindow) {
    NSView* pView = (__bridge NSView*)reinterpret_cast<void*>(pWindow->winId());
    NSWindow* pNativeWindow = pView.window;
    if (!pNativeWindow) {
        return;
    }
    pNativeWindow.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    pNativeWindow.titlebarAppearsTransparent = YES;
    pNativeWindow.titleVisibility = NSWindowTitleHidden;
    pNativeWindow.backgroundColor = NSColor.blackColor;
}
