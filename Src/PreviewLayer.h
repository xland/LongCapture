#pragma once

#include "Common.h"
#include "CaptureUtil.h"

// 滚动过程中的预览图像元素：底边严格锁在截图区域底边（同一水平线，绝不向下挪）。
// 按「最多 kPreviewWidth 宽 × 选区底边以上的可用高」等比缩放：图太长时缩短高度、
// 宽度跟着变窄，整图始终可见且不变形，顶边也不会冲出屏幕。
// 派生 dui::Image 以使用 protected SetPixels 直接喂 BGRA 像素。
class PreviewLayer final : public dui::Image {
public:
    // full: 当前完整结果图；selection: 选区（物理像素）；
    // workArea: 选区所在显示器工作区（物理像素）；windowScale: 宿主窗口缩放。
    void Update(const ImageBuffer& full, const ScreenRect& selection,
                const dui::Rect& workArea, float windowScale);
    void Clear();

    bool HasPreview() const noexcept { return visible_; }

protected:
    // 预览区吃掉指针事件，避免点击/拖动落到下面的九宫格选区层。
    bool HandlePointerDown(dui::PointerEvent& ev) override;
    bool HandlePointerMove(dui::PointerEvent& ev) override;
    bool HandlePointerUp(dui::PointerEvent& ev) override;

private:
    bool visible_{ false };
};
