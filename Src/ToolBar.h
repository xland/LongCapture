#pragma once

#include "Common.h"

class MainApp;

// 独立工具条窗口：三个图标按钮（保存 / 剪贴板 / 取消）。
// 位置：选区右下 → 右上 → 上方右侧覆盖（上下都不足时）。
class ToolBar final : public dui::Window {
public:
    ToolBar();

    void setHost(MainApp* host) noexcept { host_ = host; }
    void show();
    void hide() { Hide(); }
    void excludeFromCapture();

    // 按选区与显示器工作区重新定位。
    void position(const ScreenRect& sel);
    // 重新计算按钮宽度（DPI 变化后）。
    void reflow();

private:
    void rebuild();

    MainApp* host_{ nullptr };
    float widthDip_{ 96.f };
};
