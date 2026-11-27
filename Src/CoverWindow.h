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
    void setOnEscape(std::function<void()> fn) { onEscape_ = std::move(fn); }
    void setOnWheel(std::function<void()> fn) { onWheel_ = std::move(fn); }
    // 供全局钩子回投的 UI 任务调用（钩子 lambda 不是成员函数，需公有入口）。
    void fireWheel() { if (onWheel_) onWheel_(); }

    // 把选区从窗口区域抠掉（滚轮直达目标窗口）；传空矩形恢复整窗。
    void hollowSelection(const ScreenRect& sel);
    void restoreRegion();

    // 安装/卸载低级鼠标钩子（在窗口创建后调用）。
    void installWheelHook();
    void removeWheelHook();

    // 滚动截图阶段整窗让出鼠标（滚轮落到目标窗口）；选区阶段保持接收鼠标。
    void setMouseThrough(bool through) noexcept { mouseThrough_ = through; }

protected:
    bool OnNcHitTest(dui::Vec2 pt, dui::HitTestCode& hit) override;
    void OnCreate() override;
    void OnDpiChanged(const dui::DpiChanged&) override;

private:
    static LRESULT CALLBACK cursorSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                           UINT_PTR, DWORD_PTR ref);

    SelectionLayer* layer_{ nullptr };
    PreviewLayer* preview_{ nullptr };
    std::function<void()> onEscape_;
    std::function<void()> onWheel_;
    HHOOK wheelHook_{ nullptr };
    bool mouseThrough_{ false };
};
