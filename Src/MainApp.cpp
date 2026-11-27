#include "pch.h"
#include "MainApp.h"
#include "PreviewLayer.h"
#include "CaptureUtil.h"

// 虚拟桌面物理矩形（全局唯一定义，run() 启动时初始化）。
ScreenRect g_desktop;

int MainApp::run() {
    // 必须在任何窗口创建前初始化：coverDesktop() 首次读取 g_desktop。
    const dui::Rect virtualBounds = dui::Screen::VirtualBounds();
    g_desktop = {
        (long)virtualBounds.x, (long)virtualBounds.y,
        (long)virtualBounds.Right(), (long)virtualBounds.Bottom() };

    if (!app_.AddWindow(cover_)) return 1;
    cover_.coverDesktop();
    if (!app_.AddWindow(toolbar_)) return 1;
    toolbar_.Hide();
    toolbar_.excludeFromCapture();
    toolbar_.setHost(this);
    toolbar_.SetTopmost(true);

    cover_.setOnEscape([this] { onCancel(); });
    cover_.setOnWheel([this] { onWheel(); });
    cover_.layer()->setOnSelected([this](ScreenRect r) { onSelectionDone(r); });
    cover_.layer()->setOnCancel([this] { onCancel(); });
    cover_.initWindowRects();
    return app_.Run();
}

void MainApp::onSelectionDone(ScreenRect rect) {
    if (capturing_ || finishing_) return;
    selection_ = rect;
    cover_.layer()->setLocked(true);

    // 进入滚动阶段：抓第一帧作基线，抠洞让滚轮落到目标窗口，装钩子监听真实滚轮。
    stitch_.Begin(rect);
    capturing_ = true;
    cover_.hollowSelection(rect);
    cover_.setMouseThrough(true);
    cover_.installWheelHook();
    updatePreview();

    // 工具条：三按钮，定位到选区右下/右上/上方右侧。
    toolbar_.show();
    toolbar_.position(rect);
}

void MainApp::updatePreview() {
    if (!stitch_.HasImage()) return;
    const dui::ScreenInfo scr = dui::Screen::FromPoint(
        (float)((selection_.left + selection_.right) / 2),
        (float)((selection_.top + selection_.bottom) / 2));
    cover_.preview()->Update(stitch_.Result(), selection_, scr.workAreaPx, cover_.Scale());
}

void MainApp::onWheel() {
    if (!capturing_ || finishing_) return;
    if (stitch_.ReachedLimit()) return;
    if (stitch_.Step()) updatePreview();
}

void MainApp::finish(bool save, bool clipboard) {
    if (finishing_) return;
    finishing_ = true;
    capturing_ = false;
    cover_.removeWheelHook();
    cover_.restoreRegion();
    toolbar_.hide();

    if (save || clipboard) {
        const ImageBuffer& result = stitch_.Result();
        if (!result.data.empty()) {
            if (save) {
                const std::wstring name = DefaultFileName(L"png");
                const std::wstring path = PickSavePath((HWND)toolbar_.NativeHandle(), name.c_str());
                if (!path.empty()) SavePng(path, result);
            }
            if (clipboard) CopyImageToClipboard(result);
        }
    }
    app_.Quit(0);
}

void MainApp::onSave() { finish(true, false); }
void MainApp::onCopy() { finish(false, true); }
void MainApp::onCancel() { finish(false, false); }
