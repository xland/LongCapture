#pragma once

#include <functional>
#include "Common.h"
#include "SelectionLayer.h"

class PreviewLayer;   // 前置声明：定义在 PreviewLayer.h，cpp 中 include 完整类型

// 全屏覆盖窗口：承载选区层与预览层；滚动截图阶段把选区从窗口区域抠洞，
// 让滚轮消息落到目标窗口；自身用 WH_MOUSE_LL 全局钩子监听真实滚轮。
class CoverWindow final : public dui::Window {
public:
    CoverWindow();

    SelectionLayer* layer() noexcept { return layer_; }
    PreviewLayer* preview() noexcept { return preview_; }

    void coverDesktop();
    void initWindowRects();
    // --region 等预设选区：首帧前就给定选区，跳过启动时的光标高亮。
    void setInitialSelection(const ScreenRect& sel) { initialSel_ = sel; hasInitialSel_ = true; }
    void setOnEscape(std::function<void()> fn) { onEscape_ = std::move(fn); }
    void setOnWheel(std::function<void()> fn) { onWheel_ = std::move(fn); }
    // 选区定稿后第一次滚轮：同步锁定选区、挖洞并让鼠标穿透，供钩子把该次滚轮转发给目标窗口。
    void setOnWheelBegin(std::function<void()> fn) { onWheelBegin_ = std::move(fn); }
    bool beginCaptureFromHook();
    // 全局钩子回投的 UI 任务调用：真实滚轮到达后，等目标窗口滚动停稳再抓帧。
    // 已有待抓帧时直接合并，连续滚动按固定节拍采样，避免抓到动画中间帧。
    void scheduleWheelCapture();
    void cancelWheelCapture();

    // 把选区从窗口区域抠掉（滚轮直达目标窗口）：走 DUI 的 DIP 多边形区域 API。
    void hollowSelection(const ScreenRect& sel);
    void restoreRegion();

    // 安装/卸载低级鼠标钩子（在窗口创建后调用）。
    void installWheelHook();
    void removeWheelHook();

    // 滚动截图阶段整窗让出鼠标（走 DUI Window::SetMouseThrough）；选区阶段保持接收鼠标。
    void setMouseThrough(bool through) { SetMouseThrough(through); }

protected:
    void OnCreate() override;
    void OnDpiChanged(const dui::DpiChanged&) override;

private:
    static LRESULT CALLBACK cursorSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                           UINT_PTR, DWORD_PTR ref);

    SelectionLayer* layer_{ nullptr };
    PreviewLayer* preview_{ nullptr };
    std::function<void()> onEscape_;
    std::function<void()> onWheel_;
    std::function<void()> onWheelBegin_;
    HHOOK wheelHook_{ nullptr };
    unsigned wheelTimerId_{ 0 };
    ScreenRect initialSel_{};
    bool hasInitialSel_{ false };
};
