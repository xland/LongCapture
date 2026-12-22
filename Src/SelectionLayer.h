#pragma once

#include <functional>
#include <vector>
#include "Common.h"

// 选区层：铺满虚拟桌面，画四块遮罩 + 蓝色选区框 + 窗口高亮吸附。
// 从 ScreenRecorder 的 SelectionLayer 精简而来（去掉倒计时/数字相关）。
class SelectionLayer final : public dui::Element {
public:
    enum class Stage { Select, Locked, Capturing };

    void setStage(Stage s) { stage_ = s; InvalidatePaint(); }
    Stage stage() const noexcept { return stage_; }
    void refresh() { InvalidatePaint(); }
    void initWindowRects(HWND self);
    // 按 DIP 位置（相对虚拟桌面左上角）确定高亮窗口并进入悬停态：
    // 启动时先用当前光标位置给定初始高亮，首帧遮罩就带挖空。
    void highlightAt(dui::Vec2 pos);
    void setSelection(ScreenRect r);

    void setOnCancel(std::function<void()> fn) { onCancel_ = std::move(fn); }
    void setOnSelected(std::function<void(ScreenRect)> fn) { onSelected_ = std::move(fn); }

    bool hasRect() const noexcept { return sel_.width() > 4 && sel_.height() > 4; }
    ScreenRect selection() const noexcept { return sel_; }

    void OnPaint(dui::graphics::Painter& p, const dui::StyleContext&, float scale) override;
    bool HandlePointerDown(dui::PointerEvent& ev) override;
    bool HandlePointerMove(dui::PointerEvent& ev) override;
    bool HandlePointerUp(dui::PointerEvent& ev) override;

protected:
    dui::Vec2 MeasureContent(const dui::StyleContext&, const dui::Vec2&) const override {
        return {};   // 内容由 FlexGrow 撑满
    }

private:
    float scale() const { return GetWindow()->Scale(); }
    ScreenRect toScreenRect(float x0, float y0, float x1, float y1) const;

    struct EnumCtx { HWND self{}; std::vector<ScreenRect>* out{}; };
    static BOOL CALLBACK enumWindow(HWND hwnd, LPARAM lp);
    void initWinRects(HWND self);
    void highlightWindow(dui::Vec2 pos);

    ScreenRect sel_{};
    dui::Vec2 press_{};
    bool dragging_{ false }, moved_{ false }, hoverInit_{ false };
    Stage stage_{ Stage::Select };
    dui::Vec2 hoverPos_{};
    std::vector<ScreenRect> winRects_;
    std::function<void()> onCancel_;
    std::function<void(ScreenRect)> onSelected_;
};
