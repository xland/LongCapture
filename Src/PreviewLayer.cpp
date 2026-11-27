#include "pch.h"
#include "PreviewLayer.h"

namespace {
// 预览容器固定宽度（DIP）与上下留白。
constexpr float kPreviewWidth = 176.f;
constexpr float kPreviewMargin = 8.f;
constexpr float kGap = 10.f;
}  // namespace

void PreviewLayer::Clear() {
    visible_ = false;
    SetStyle(dui::Style().Position(dui::Position::Absolute)
        .Left(0.f).Top(0.f).Width(0.f).Height(0.f));
    InvalidatePaint();
}

void PreviewLayer::Update(const ImageBuffer& full, const ScreenRect& selection,
                          const dui::Rect& workArea, float windowScale) {
    if (full.w <= 0 || full.h <= 0 || full.data.empty()) return;
    visible_ = true;

    // 预览尺寸（DIP）：宽度固定，高度按结果图宽高比缩放；过高时按可用高度收窄（保持比例）。
    const float scaleX = kPreviewWidth / (float)full.w;
    float previewW = kPreviewWidth;
    float previewH = (float)full.h * scaleX;
    const float availableH = (workArea.h / windowScale) - 2.f * kPreviewMargin;
    if (previewH > availableH && availableH > 0.f) {
        const float k = availableH / previewH;
        previewH = availableH;
        previewW *= k;
    }

    // 定位：选区右侧优先，右侧空间不足改左侧，都不足仍在右侧（宁可显示不全）。
    const float selLeft = (selection.left - g_desktop.left) / windowScale;
    const float selTop = (selection.top - g_desktop.top) / windowScale;
    const float selRight = (selection.right - g_desktop.left) / windowScale;

    const float workLeft = (workArea.x - g_desktop.left) / windowScale;
    const float workRight = (workArea.Right() - g_desktop.left) / windowScale;
    const float workTop = (workArea.y - g_desktop.top) / windowScale;
    const float workBottom = (workArea.Bottom() - g_desktop.top) / windowScale;

    float x = selRight + kGap;
    if (x + previewW > workRight) {
        const float leftX = selLeft - kGap - previewW;
        if (leftX >= workLeft) x = leftX;
    }
    // 垂直：与选区顶部对齐，夹在工作区内。
    float y = selTop;
    y = (std::max)(y, workTop + kPreviewMargin);
    y = (std::min)(y, workBottom - kPreviewMargin - previewH);
    if (y < workTop) y = workTop;

    SetStyle(dui::Style().Position(dui::Position::Absolute)
        .Left(x).Top(y).Width(previewW).Height(previewH));

    // 喂像素：SetPixels 只更新纹理，需手动标脏。
    SetPixels((uint32_t)full.w, (uint32_t)full.h, std::vector<uint8_t>(full.data));
    InvalidateLayout();
    InvalidatePaint();
}
