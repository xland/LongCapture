#pragma once

#include "Common.h"
#include "CaptureUtil.h"

// 滚动过程中的预览图像元素：容器宽度固定（DIP），图片按宽高比 contain 缩放。
// 随着结果图变长，等比缩小以塞进「固定宽 × 工作区可用高」的容器。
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
