#include "pch.h"
#include <commctrl.h>
#include "DUI/Core/Dispatcher.h"
#include "CoverWindow.h"
#include "PreviewLayer.h"

namespace {
CoverWindow* g_hookOwner{ nullptr };
constexpr unsigned kWheelSettleMs = 250;   // 与原项目一致：等平滑滚动基本停稳再抓

// WH_MOUSE_LL 回调运行在安装线程（UI 线程）上下文，只做轻量判断，
// 抓帧通过 Dispatcher 回投到 UI 任务队列，避免长时间阻塞钩子链。
LRESULT CALLBACK WheelHookProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode >= 0 && g_hookOwner != nullptr &&
        (wp == WM_MOUSEWHEEL || wp == WM_MOUSEHWHEEL)) {
        auto* ms = reinterpret_cast<MSLLHOOKSTRUCT*>(lp);
        const ScreenRect sel = g_hookOwner->layer()->selection();
        if (ms->pt.x >= sel.left && ms->pt.x <= sel.right &&
            ms->pt.y >= sel.top && ms->pt.y <= sel.bottom) {
            const bool first = g_hookOwner->beginCaptureFromHook();
            if (first) {
                // 第一次滚轮同步挖洞后，把这一次真实滚轮转发给底层目标窗口。
                // 不调用 SendInput；同时返回 1 抑制原消息，避免目标窗口滚两次。
                HWND target = WindowFromPoint(ms->pt);
                if (target != nullptr) {
                    const WPARAM fwp = MAKEWPARAM(HIWORD(ms->mouseData), 0);
                    const LPARAM flp = MAKELPARAM(ms->pt.x, ms->pt.y);
                    PostMessageW(target, (UINT)wp, fwp, flp);
                }
            }
            dui::Dispatcher::Shared().Post([] {
                if (g_hookOwner) g_hookOwner->scheduleWheelCapture();
            });
            if (first) return 1;
        }
    }
    return CallNextHookEx(nullptr, nCode, wp, lp);
}
}  // namespace

CoverWindow::CoverWindow()
    : dui::Window(dui::WindowOptions{
          .title = L"LongCapture", .width = 800.f, .height = 600.f,
          .frameless = true, .transparent = true, .center = false, .resizable = false,
          .doubleClickMaximize = false, .topmost = true, .toolWindow = true, .noActivate = true }) {
}

void CoverWindow::initWindowRects() { layer_->initWindowRects(NativeHandle()); }

void CoverWindow::coverDesktop() {
    SetBoundsPx(dui::Rect{ (float)g_desktop.left, (float)g_desktop.top,
                           (float)g_desktop.width(), (float)g_desktop.height() });
    restoreRegion();
    if (layer_) layer_->refresh();
}

void CoverWindow::restoreRegion() {
    // 走 DUI 窗口区域 API：ClearRegion 恢复矩形窗口，框架负责句柄回收。
    ClearRegion();
    if (layer_) layer_->refresh();
}

void CoverWindow::hollowSelection(const ScreenRect& sel) {
    // DUI 的形状 API 吃窗口左上角为原点的 DIP 几何；用一条带零宽切口的
    // 复合轮廓表达「整窗减选区」（ALTERNATE 奇偶填充把内圈变成洞）。
    const float l = PxToDip((float)(sel.left - g_desktop.left));
    const float t = PxToDip((float)(sel.top - g_desktop.top));
    const float r = PxToDip((float)(sel.right - g_desktop.left));
    const float b = PxToDip((float)(sel.bottom - g_desktop.top));
    const float w = PxToDip((float)g_desktop.width());
    const float h = PxToDip((float)g_desktop.height());
    SetPolygonRegion({ { 0.f, t }, { 0.f, 0.f }, { w, 0.f }, { w, h }, { 0.f, h },
                       { 0.f, t }, { l, t }, { l, b }, { r, b }, { r, t }, { l, t } });
    if (layer_) layer_->refresh();
}

void CoverWindow::installWheelHook() {
    if (wheelHook_) return;
    g_hookOwner = this;
    // WH_MOUSE_LL 在 UI 线程安装：回调随本线程消息循环派发，无需 DLL。
    wheelHook_ = SetWindowsHookExW(WH_MOUSE_LL, WheelHookProc, GetModuleHandle(nullptr), 0);
}

bool CoverWindow::beginCaptureFromHook() {
    if (layer_ == nullptr || layer_->stage() == SelectionLayer::Stage::Capturing) return false;
    if (!onWheelBegin_) return false;
    onWheelBegin_();
    return true;
}

void CoverWindow::removeWheelHook() {
    cancelWheelCapture();
    if (wheelHook_) {
        UnhookWindowsHookEx(wheelHook_);
        wheelHook_ = nullptr;
    }
    if (g_hookOwner == this) g_hookOwner = nullptr;
}

void CoverWindow::scheduleWheelCapture() {
    // 已有待抓帧时忽略后续滚轮：连续滚动合并为一次采样，
    // 否则每格滚轮都抓会在平滑动画途中留下大量错位接缝。
    if (wheelTimerId_ != 0) return;
    wheelTimerId_ = SetTimer(kWheelSettleMs, [this] {
        const unsigned fired = wheelTimerId_;
        wheelTimerId_ = 0;
        if (fired != 0) KillTimer(fired);   // DUI 定时器是周期性的，一次性触发后必须自停
        if (onWheel_) onWheel_();
    });
}

void CoverWindow::cancelWheelCapture() {
    if (wheelTimerId_ == 0) return;
    KillTimer(wheelTimerId_);
    wheelTimerId_ = 0;
}

bool CoverWindow::OnNcHitTest(dui::Vec2, dui::HitTestCode& hit) {
    if (!mouseThrough_) return false;
    hit = static_cast<dui::HitTestCode>(-1);   // HTTRANSPARENT：让鼠标直达底层窗口
    return true;
}

LRESULT CALLBACK CoverWindow::cursorSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                             UINT_PTR, DWORD_PTR ref) {
    auto* self = reinterpret_cast<CoverWindow*>(ref);
    if (msg == WM_HOTKEY && wp == 1) {
        if (self->onEscape_) self->onEscape_();
        return 0;
    }
    if (msg == WM_NCDESTROY) {
        UnregisterHotKey(hwnd, 1);
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void CoverWindow::OnCreate() {
    // 关键：抓屏用 GDI BitBlt 抓 screen DC，若覆盖窗口本身可见（灰色遮罩 + 蓝色选区框），
    // 就会被一起抓进结果图。设 WDA_EXCLUDEFROMCAPTURE 让抓屏直接排除整窗。
    // ScreenRecorder 只对工具条设这个标记（录制要拍到桌面上的应用），
    // 但我们截长图不需要把宿主遮罩拍进去，宿主整窗都排除才对。
    SetWindowDisplayAffinity(NativeHandle(), WDA_EXCLUDEFROMCAPTURE);
    SetCursor(LoadCursorW(nullptr, IDC_CROSS));
    RegisterHotKey(NativeHandle(), 1, 0, VK_ESCAPE);
    SetWindowSubclass(NativeHandle(), &CoverWindow::cursorSubclass, 1,
                      reinterpret_cast<DWORD_PTR>(this));
    dui::Panel* root = Root();
    root->SetStyle(dui::Style().FlexDirection(dui::FlexDirection::Column));
    layer_ = root->AddChild<SelectionLayer>(dui::Style().FlexGrow(1.f).Cursor(dui::Cursor::Crosshair));
    preview_ = root->AddChild<PreviewLayer>(dui::Style().Position(dui::Position::Absolute));
}

void CoverWindow::OnDpiChanged(const dui::DpiChanged&) { coverDesktop(); }
