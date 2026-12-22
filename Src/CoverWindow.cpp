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
            // 第一次滚轮先同步挖洞；这一次真实滚轮继续往下传，直接落到目标窗口。
            // 不能再 PostMessage 转发并 return 1：很多窗口不处理这种合成滚轮，
            // 表现为第一次滚动无效、第二次才生效。
            g_hookOwner->beginCaptureFromHook();
            dui::Dispatcher::Shared().Post([] {
                if (g_hookOwner) g_hookOwner->scheduleWheelCapture();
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
          .doubleClickMaximize = false, .topmost = true, .toolWindow = true, .noActivate = true,
          .corner = dui::WindowCorner::NoRound }) {
}

void CoverWindow::initWindowRects() { layer_->initWindowRects(NativeHandle()); }

void CoverWindow::coverDesktop() {
    SetBoundsPx(dui::Rect{ (float)g_desktop.left, (float)g_desktop.top,
                           (float)g_desktop.width(), (float)g_desktop.height() });
    restoreRegion();
    if (layer_) layer_->refresh();
}

void CoverWindow::restoreRegion() {
    // 全屏 transparent 窗必须设整窗矩形 rgn，否则 DWM 把透明区合成成白板。
    // 新 DUI API 收窗口左上角为原点的 DIP 绝对几何。
    SetRectRegion(dui::Rect{ 0.f, 0.f, PxToDip((float)g_desktop.width()),
                             PxToDip((float)g_desktop.height()) });
    if (layer_) layer_->refresh();
}

void CoverWindow::hollowSelection(const ScreenRect& sel) {
    // 交给框架拼「整窗减洞」的复合轮廓：holeDip 用窗口左上角原点的 DIP。
    const dui::Rect hole{
        PxToDip((float)(sel.left - g_desktop.left)),
        PxToDip((float)(sel.top - g_desktop.top)),
        PxToDip((float)(sel.width())),
        PxToDip((float)(sel.height())) };
    SetHoleRegion(hole);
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

LRESULT CALLBACK CoverWindow::cursorSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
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
    // 不给覆盖窗设 WDA_EXCLUDEFROMCAPTURE：全屏透明窗上它会让 BitBlt/ImageGrab
    // 抓到整屏纯黑。抓帧前由 MainApp 临时把选区从窗口区域挖掉，遮罩/蓝框不会进图。
    SetCursor(LoadCursorW(nullptr, IDC_CROSS));
    RegisterHotKey(NativeHandle(), 1, 0, VK_ESCAPE);
    SetWindowSubclass(NativeHandle(), &CoverWindow::cursorSubclass, 1,
                      reinterpret_cast<DWORD_PTR>(this));
    dui::Panel* root = Root();
    root->SetStyle(dui::Style().FlexDirection(dui::FlexDirection::Column));
    layer_ = root->AddChild<SelectionLayer>(dui::Style().FlexGrow(1.f).Cursor(dui::Cursor::Crosshair));
    preview_ = root->AddChild<PreviewLayer>(dui::Style().Position(dui::Position::Absolute));

    // 启动时序：先铺满桌面，再枚举可见窗口并用当前光标确定高亮区域，最后才让首帧绘制遮罩。
    // OnCreate 时窗口尚未显示（AddWindow 会在首帧渲染之后才 Show），首帧可见时已经是
    // 带高亮挖空的全屏遮罩，不会先以默认尺寸/无选区显示一帧再跳到高亮区而闪烁。
    coverDesktop();
    layer_->initWindowRects(NativeHandle());
    if (hasInitialSel_) {
        layer_->setSelection(initialSel_);
    } else {
        POINT pt{};
        if (GetCursorPos(&pt)) {
            const float s = Scale();
            layer_->highlightAt(dui::Vec2{
                static_cast<float>(pt.x - g_desktop.left) / s,
                static_cast<float>(pt.y - g_desktop.top) / s });
        }
    }
}

void CoverWindow::OnDpiChanged(const dui::DpiChanged&) { coverDesktop(); }
