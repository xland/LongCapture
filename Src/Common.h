#pragma once

#include "DUI/DUI.h"

// 虚拟桌面物理矩形（可为负坐标），在 MainApp::run() 启动时初始化。
struct ScreenRect {
    long left{}, top{}, right{}, bottom{};
    long width() const noexcept { return right - left; }
    long height() const noexcept { return bottom - top; }
};
extern ScreenRect g_desktop;

constexpr dui::Color kBlue = 0xFF1677FF;
constexpr dui::Color kWhite = 0xFFFFFFFF;
constexpr dui::Color kPanel = 0xFFF7F8FA;
constexpr dui::Color kInk = 0xFF1F2329;
constexpr dui::Color kMutedInk = 0xFF646A73;
constexpr dui::Color kRed = 0xFFE34D59;

// 长截图高度上限（物理像素），与老项目一致。
constexpr int kMaxStitchHeight = 36000;
