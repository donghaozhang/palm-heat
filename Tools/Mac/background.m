// 自动测试用：让游戏一直待在后台。不抢焦点，不进程序坞，不挡别的窗口，不碰鼠标，画面照常渲染，可以截图。
// 编成动态库，用 DYLD_INSERT_LIBRARIES 带进游戏进程；playtest.py 会自己编译和加载，不用改游戏。
//
// 窗口不能最小化，也不能完全移出屏幕，否则 macOS 会停掉它的画面。所以把它停在最右边那块屏幕的右下角外面，
// 只留 Corner 个点在屏幕里，那里正好是窗口透明的圆角，看不见也点不到。
//
// 只能用窗口模式。全屏会占掉用户的屏幕，这里不让它发生，引擎却会一直等，所以 playtest.py 直接拒绝全屏。
#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>

static const CGFloat Corner = 4;

// 引擎会藏鼠标、锁鼠标、挪鼠标，全屏时还会让屏幕变黑、改分辨率。这些对整台电脑生效，在后台也一样，所以拦下，每种只记一行
#define SKIP(Name, Result, ...) \
    static CGError Skip##Name(__VA_ARGS__) { \
        static dispatch_once_t Once; dispatch_once(&Once, ^{ fprintf(stderr, "background: skipped " #Name "\n"); }); return Result; } \
    __attribute__((used, section("__DATA,__interpose"))) static const void *Pair##Name[2] = { (const void *)Skip##Name, (const void *)Name };
SKIP(CGWarpMouseCursorPosition, kCGErrorSuccess, CGPoint Point)
SKIP(CGAssociateMouseAndMouseCursorPosition, kCGErrorSuccess, boolean_t Connected)
SKIP(CGDisplayHideCursor, kCGErrorSuccess, CGDirectDisplayID Display)
SKIP(CGDisplayShowCursor, kCGErrorSuccess, CGDirectDisplayID Display)
SKIP(CGAcquireDisplayFadeReservation, kCGErrorFailure, CGDisplayReservationInterval Seconds, CGDisplayFadeReservationToken *Token)
SKIP(CGDisplayCapture, kCGErrorFailure, CGDirectDisplayID Display)
SKIP(CGDisplaySetDisplayMode, kCGErrorFailure, CGDirectDisplayID Display, CGDisplayModeRef Mode, CFDictionaryRef Options)

static IMP Replace(Class Type, SEL Name, id Block) {
    return method_setImplementation(class_getInstanceMethod(Type, Name), imp_implementationWithBlock(Block));
}

static NSPoint Parked(NSSize Size) {
    NSRect Best = NSZeroRect;
    for (NSScreen *Each in NSScreen.screens) {              // 最靠右的屏幕；一样靠右就取更低的那块
        NSRect Frame = Each.frame;
        if (NSMaxX(Frame) > NSMaxX(Best) || (NSMaxX(Frame) == NSMaxX(Best) && NSMinY(Frame) < NSMinY(Best))) Best = Frame;
    }
    return NSMakePoint(NSMaxX(Best) - Corner, NSMinY(Best) + Corner - Size.height);
}

__attribute__((constructor)) static void Begin(void) { @autoreleasepool {
    // 还没向系统登记就声明自己是纯后台程序：macOS 不会让它变成当前程序，程序坞里也不出现图标。
    // 只写成附属程序（Accessory）不够，实测有一次还是被系统放到了最前面。
    @try { [(NSMutableDictionary *)NSBundle.mainBundle.infoDictionary setObject:@"1" forKey:@"LSBackgroundOnly"]; } @catch (id Error) {}

    Class App = NSApplication.class, Window = NSWindow.class;
    NSNotificationCenter *Center = NSNotificationCenter.defaultCenter;
    __block IMP SetPolicy = Replace(App, @selector(setActivationPolicy:), ^BOOL(id Self, NSInteger Policy) {
        return ((BOOL (*)(id, SEL, NSInteger))SetPolicy)(Self, @selector(setActivationPolicy:), NSApplicationActivationPolicyProhibited); });
    [Center addObserverForName:NSApplicationWillFinishLaunchingNotification object:nil queue:nil
        usingBlock:^(NSNotification *Note) { [NSApp setActivationPolicy:NSApplicationActivationPolicyProhibited]; }];
    Replace(App, @selector(activateIgnoringOtherApps:), ^(id Self, BOOL Others) {});       // 引擎打开窗口时会调用它，把自己叫到最前面

    // 引擎会监听整台电脑的鼠标移动，顺带读 Shift、Option、Command。不拦的话，用户在别处按着这些键动鼠标，游戏里的人就会跑、慢走、蹲下
    Replace(object_getClass(NSEvent.class), @selector(addGlobalMonitorForEventsMatchingMask:handler:), ^id(id Self, NSEventMask Mask, id Handler) { return nil; });
    Replace(NSClassFromString(@"GCMouseInput"), NSSelectorFromString(@"setMouseMovedHandler:"), ^(id Self, id Handler) {});

    // 报错弹窗没人点：写进运行记录，按最后一个按钮（“取消”“否”，或者唯一的“好”）
    Replace(NSAlert.class, @selector(runModal), ^NSModalResponse(NSAlert *Self) {
        fprintf(stderr, "background: alert: %s | %s\n", Self.messageText.UTF8String, Self.informativeText.UTF8String);
        return NSAlertFirstButtonReturn + MAX((NSInteger)Self.buttons.count, 1) - 1; });

    // 不管引擎想把窗口放哪，都停到屏幕角外面；接上、拔掉显示器或者改了分辨率，就重新停一次
    __block IMP SetFrame = Replace(Window, @selector(setFrame:display:), ^(NSWindow *Self, NSRect Frame, BOOL Display) {
        Frame.origin = Parked(Frame.size);
        ((void (*)(id, SEL, NSRect, BOOL))SetFrame)(Self, @selector(setFrame:display:), Frame, Display); });
    __block IMP SetOrigin = Replace(Window, @selector(setFrameOrigin:), ^(NSWindow *Self, NSPoint Origin) {
        ((void (*)(id, SEL, NSPoint))SetOrigin)(Self, @selector(setFrameOrigin:), Parked(Self.frame.size)); });
    Replace(Window, @selector(constrainFrameRect:toScreen:), ^NSRect(id Self, NSRect Frame, NSScreen *Screen) { return Frame; });
    Replace(Window, @selector(toggleFullScreen:), ^(id Self, id Sender) {});
    [Center addObserverForName:NSApplicationDidChangeScreenParametersNotification object:nil queue:nil
        usingBlock:^(NSNotification *Note) { for (NSWindow *Each in NSApp.windows) if (Each.visible) [Each setFrameOrigin:NSZeroPoint]; }];

    // 浮在上层，角上那几个点才不会被别的窗口挡住。引擎改窗口大小时会把层级改回普通层，所以固定住
    __block IMP SetLevel = Replace(Window, @selector(setLevel:), ^(NSWindow *Self, NSInteger Level) {
        ((void (*)(id, SEL, NSInteger))SetLevel)(Self, @selector(setLevel:), NSStatusWindowLevel); });
    __block IMP Order = Replace(Window, @selector(orderFrontRegardless), ^(NSWindow *Self) {
        Self.level = NSStatusWindowLevel; Self.ignoresMouseEvents = YES; Self.hasShadow = NO;
        Self.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorStationary
            | NSWindowCollectionBehaviorIgnoresCycle | NSWindowCollectionBehaviorFullScreenAuxiliary;      // 换桌面、全屏看别的程序时，画面也不停
        [Self setFrameOrigin:NSZeroPoint];
        ((void (*)(id, SEL))Order)(Self, @selector(orderFrontRegardless)); });
    Replace(Window, @selector(orderFront:), ^(NSWindow *Self, id Sender) { [Self orderFrontRegardless]; });
    Replace(Window, @selector(makeKeyAndOrderFront:), ^(NSWindow *Self, id Sender) { [Self orderFrontRegardless]; });
    Replace(Window, @selector(makeKeyWindow), ^(id Self) {});
    Replace(Window, @selector(makeMainWindow), ^(id Self) {});
} }
