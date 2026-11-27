#include "pch.h"
#include <commctrl.h>
#include "DUI/Core/Dispatcher.h"
#include "CoverWindow.h"
#include "PreviewLayer.h"

namespace {
CoverWindow* g_hookOwner{ nullptr };

// WH_MOUSE_LL 回调运行在安装线程（UI 线程）上下文，只做轻量判断，
// 抓帧通过 Dispatcher 回投到 UI 任务队列，避免长时间阻塞钩子链。
LRESULT CALLBACK WheelHookProc(int nCode, WPARAM wp, LPARAM lp) {
    if (nCode >= 0 && g_hookOwner != nullptr &&
        (wp == WM_MOUSEWHEEL || wp == WM_MOUSEHWHEEL)) {
        auto* ms = reinterpret_cast<MSLLHOOKSTRUCT*>(lp);
        const ScreenRect sel = g_hookOwner->layer()->selection();
        if (ms->pt.x >= sel.left && ms->pt.x <= sel.right &&
            ms->pt.y >= sel.top && ms->pt.y <= sel.bottom) {
            dui::Dispatcher::Shared().Post([] {
                if (g_hookOwner) g_hookOwner->fireWheel();
            });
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
    SetWindowRgn(NativeHandle(),
                 CreateRectRgn(0, 0, g_desktop.width(), g_desktop.height()), TRUE);
    if (layer_) layer_->refresh();
}

void CoverWindow::hollowSelection(const ScreenRect& sel) {
    const HWND hwnd = NativeHandle();
    HRGN whole = CreateRectRgn(0, 0, g_desktop.width(), g_desktop.height());
    HRGN hole = CreateRectRgn((int)(sel.left - g_desktop.left), (int)(sel.top - g_desktop.top),
                              (int)(sel.right - g_desktop.left), (int)(sel.bottom - g_desktop.top));
    CombineRgn(whole, whole, hole, RGN_DIFF);
    DeleteObject(hole);
    if (SetWindowRgn(hwnd, whole, TRUE) == 0) DeleteObject(whole);
    if (layer_) layer_->refresh();
}

void CoverWindow::installWheelHook() {
    if (wheelHook_) return;
    g_hookOwner = this;
    // WH_MOUSE_LL 在 UI 线程安装：回调随本线程消息循环派发，无需 DLL。
    wheelHook_ = SetWindowsHookExW(WH_MOUSE_LL, WheelHookProc, GetModuleHandle(nullptr), 0);
}

void CoverWindow::removeWheelHook() {
    if (wheelHook_) {
        UnhookWindowsHookEx(wheelHook_);
        wheelHook_ = nullptr;
    }
    if (g_hookOwner == this) g_hookOwner = nullptr;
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
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT && self->layer_ != nullptr) {
        POINT pt{};
        GetCursorPos(&pt);
        ScreenToClient(hwnd, &pt);
        const float s = self->Scale();
        const dui::Vec2 dip{ pt.x / s, pt.y / s };
        const SelectionLayer::Handle h = self->layer_->hitHandle(dip);
        LPCWSTR idc = nullptr;
        switch (h) {
            case SelectionLayer::Handle::LT: case SelectionLayer::Handle::RB: idc = IDC_SIZENWSE; break;
            case SelectionLayer::Handle::RT: case SelectionLayer::Handle::LB: idc = IDC_SIZENESW; break;
            case SelectionLayer::Handle::T:  case SelectionLayer::Handle::B:  idc = IDC_SIZENS; break;
            case SelectionLayer::Handle::L:  case SelectionLayer::Handle::R:  idc = IDC_SIZEWE; break;
            case SelectionLayer::Handle::Move: idc = IDC_SIZEALL; break;
            default: break;
        }
        if (idc != nullptr) {
            SetCursor(LoadCursorW(nullptr, idc));
            return TRUE;
        }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

void CoverWindow::OnCreate() {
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
