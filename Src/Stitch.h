#pragma once

#include "Common.h"
#include "CaptureUtil.h"

// 长截图拼接器。从老项目 CapLong 移植灰度 MSE 匹配与底部条带兜底算法，
// 去掉自动滚轮注入与定时器，改由外部（全局滚轮钩子）逐帧喂数据。
class Stitch {
public:
    // 框选完成后调用：确定选区物理矩形，抓第一帧作为基线。
    void Begin(const ScreenRect& selection);

    // 用户滚动后调用：抓一帧并与上一帧匹配，成功拼接返回 true。
    // 达到高度上限后返回 false 且不再拼接（但流程不结束，由工具条按钮收尾）。
    bool Step();

    // 是否已抓到图。
    bool HasImage() const noexcept { return !result.pixels.empty(); }
    // 是否已因达到高度上限而停止拼接。
    bool ReachedLimit() const noexcept { return reachedLimit_; }

    // 当前结果图（BGRA、top-down、行紧凑）。
    const ImageBuffer& Result() const noexcept { return result; }
    // 结果图的原始宽度（选区宽度）。
    int Width() const noexcept { return imgW_; }

private:
    void AppendFrame(const ImageBuffer& frame, int scroll);

private:
    ScreenRect selection_{};
    ImageBuffer result;
    ImageBuffer prev;
    int imgW_{ 0 }, imgH_{ 0 };
    int changeStartY_{ -1 };
    bool firstCheck_{ true };
    bool reachedLimit_{ false };
};
