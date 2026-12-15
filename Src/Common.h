#pragma once

#include "DUI/DUI.h"

// 虚拟桌面物理矩形（可为负坐标），在 MainApp::run() 启动时初始化。
struct ScreenRect {
    long left{}, top{}, right{}, bottom{};
    long width() const noexcept { return right - left; }
    long height() const noexcept { return bottom - top; }
};
extern ScreenRect g_desktop;

// 命令行选项。
struct CliOptions {
    bool hasRegion{ false };
    ScreenRect region{};   // 物理像素，多屏允许负数
    std::wstring output;   // 非空时保存按钮直接写此路径，不弹对话框
};

constexpr dui::Color kBlue = 0xFF1677FF;
constexpr dui::Color kWhite = 0xFFFFFFFF;
constexpr dui::Color kPanel = 0xFFF7F8FA;
constexpr dui::Color kInk = 0xFF1F2329;
constexpr dui::Color kMutedInk = 0xFF646A73;
constexpr dui::Color kRed = 0xFFE34D59;

// 长截图默认高度上限（物理像素），与老项目一致。
constexpr int kMaxStitchHeight = 36000;
// 运行时高度上限（物理像素）：负数 = 不限制；由 --limit=N 覆盖。
extern int g_maxStitchHeight;
