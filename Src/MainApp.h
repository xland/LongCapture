#pragma once

#include "Common.h"
#include "CoverWindow.h"
#include "ToolBar.h"
#include "Stitch.h"

// 应用总控：启动进选区态，框选完成后显示工具条并进入滚动等待；
// 全局滚轮钩子驱动拼接；工具条三个按钮收尾。
class MainApp final {
public:
    int run(const CliOptions& cli = {});

    // 工具条按钮动作。
    void onSave();
    void onCopy();
    void onCancel();

private:
    void onSelectionDone(ScreenRect rect);
    void onStartCapture();
    void onWheel();
    void finish(bool save, bool clipboard);
    void updatePreview();
    void scheduleBaseRefresh();

    dui::App app_;
    CoverWindow cover_;
    ToolBar toolbar_;
    Stitch stitch_;
    std::wstring outputPath_;   // --output：非空时保存按钮直接写此路径
    ScreenRect selection_{};
    bool capturing_{ false };   // 是否处于滚动等待/拼接阶段
    bool finishing_{ false };   // 避免按钮重复触发
    int settleRetry_{ 0 };      // 抓到动画中间帧时再等一轮重抓
};
