#include "pch.h"
#include <dwmapi.h>
#include "DUI/Core/Dispatcher.h"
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
    cover_.setOnWheelBegin([this] { onStartCapture(); });
    cover_.layer()->setOnSelected([this](ScreenRect r) { onSelectionDone(r); });
    cover_.layer()->setOnCancel([this] { onCancel(); });
    cover_.initWindowRects();
    return app_.Run();
}

void MainApp::onSelectionDone(ScreenRect rect) {
    if (capturing_ || finishing_) return;
    selection_ = rect;
    // 一次性确定选区：没有调整态，框选松手即定稿。
    cover_.layer()->setSelection(rect);
    cover_.installWheelHook();
    toolbar_.show();
    toolbar_.position(rect);
    scheduleBaseRefresh();
}

void MainApp::scheduleBaseRefresh() {
    // 双重 Post + DwmFlush：等选区框/工具条渲染提交并合成后再抓首帧。
    dui::Dispatcher::Shared().Post([this] {
        dui::Dispatcher::Shared().Post([this] {
            if (capturing_ || finishing_) return;
            if (!cover_.layer()->hasRect()) return;
            selection_ = cover_.layer()->selection();
            // 框选定稿后重新置顶：覆盖宿主承载预览区，工具条是独立窗口。
            cover_.SetTopmost(true);
            toolbar_.SetTopmost(true);
            toolbar_.position(selection_);

            // 暂时把选区从覆盖窗口挖掉再抓首帧：遮罩/蓝框不进图，
            // 也避免整窗 WDA_EXCLUDEFROMCAPTURE 在 layered 窗口上导致抓到纯黑。
            cover_.hollowSelection(selection_);
            DwmFlush();
            stitch_.Begin(selection_);
            cover_.restoreRegion();
            updatePreview();
        });
    });
}

void MainApp::onStartCapture() {
    if (capturing_ || finishing_) return;
    const ScreenRect rect = cover_.layer()->selection();
    if (rect.width() <= 0 || rect.height() <= 0) return;
    selection_ = rect;
    cover_.layer()->setStage(SelectionLayer::Stage::Capturing);

    // 第一次滚轮就挖洞/穿透，并把该次真实滚轮转发给目标窗口，目标窗口立即开始滚动。
    cover_.hollowSelection(rect);
    cover_.setMouseThrough(true);
    cover_.installWheelHook();
    capturing_ = true;
    settleRetry_ = 0;

    toolbar_.position(rect);
    // 用最终选区再抓一次：既保证调整后的首帧准确，也让 prev 对齐真正开始滚动前的画面。
    stitch_.Begin(rect);
    updatePreview();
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
    if (stitch_.ReachedLimit()) {
        settleRetry_ = 0;
        return;
    }
    if (stitch_.Step()) {
        settleRetry_ = 0;
        updatePreview();
        return;
    }
    // 帧在变但没匹配出滚动量，多半还是平滑动画的中间帧：再等一轮重抓。
    // 不自动停止，重抓仍对不上时继续等用户下一次真实滚轮。
    if (settleRetry_ < 1) {
        ++settleRetry_;
        cover_.scheduleWheelCapture();
    } else {
        settleRetry_ = 0;
    }
}

void MainApp::finish(bool save, bool clipboard) {
    if (finishing_) return;
    finishing_ = true;
    capturing_ = false;
    settleRetry_ = 0;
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
