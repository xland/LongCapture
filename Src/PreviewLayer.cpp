#include "pch.h"
#include "PreviewLayer.h"

namespace {
// 预览容器固定宽度（DIP）与上下留白。
constexpr float kPreviewWidth = 152.f;
constexpr float kPreviewMargin = 8.f;
constexpr float kGap = 10.f;

// 长图缩到预览尺寸时跨度很大，GPU 双线性只看 2x2 邻域仍会保留颗粒感。
// 先在 CPU 按目标显示尺寸做盒式平均，再交给 Image 的线性采样，预览会柔和很多。
ImageBuffer DownscaleBox(const ImageBuffer& src, int dstW, int dstH) {
    const int srcW = (int)src.width, srcH = (int)src.height;
    ImageBuffer dst;
    dst.width = (uint32_t)dstW;
    dst.height = (uint32_t)dstH;
    dst.pixels.assign((size_t)dstW * dstH * 4, 0);
    if (dstW >= srcW && dstH >= srcH) {
        dst.pixels = src.pixels;
        return dst;
    }

    std::vector<uint32_t> xmap((size_t)srcW), ymap((size_t)srcH);
    for (int x = 0; x < srcW; ++x) {
        xmap[x] = (uint32_t)((size_t)x * (size_t)dstW / (size_t)srcW);
    }
    for (int y = 0; y < srcH; ++y) {
        ymap[y] = (uint32_t)((size_t)y * (size_t)dstH / (size_t)srcH);
    }

    const size_t outPixels = (size_t)dstW * (size_t)dstH;
    std::vector<uint32_t> counts(outPixels, 0);
    std::vector<uint64_t> sums(outPixels * 4, 0);
    for (int y = 0; y < srcH; ++y) {
        const uint32_t oy = ymap[y];
        const BYTE* s = src.pixels.data() + (size_t)y * (size_t)srcW * 4;
        uint64_t* d = sums.data() + (size_t)oy * (size_t)dstW * 4;
        for (int x = 0; x < srcW; ++x) {
            const uint32_t ox = xmap[x];
            const BYTE* p = s + (size_t)x * 4;
            uint64_t* q = d + (size_t)ox * 4;
            q[0] += p[0]; q[1] += p[1]; q[2] += p[2]; q[3] += p[3];
            ++counts[(size_t)oy * (size_t)dstW + ox];
        }
    }
    for (size_t i = 0; i < outPixels; ++i) {
        const uint32_t n = counts[i];
        if (n == 0) continue;
        for (int c = 0; c < 4; ++c) {
            dst.pixels[i * 4 + c] = (BYTE)(sums[i * 4 + c] / n);
        }
    }
    return dst;
}
}  // namespace

void PreviewLayer::Clear() {
    visible_ = false;
    dui::Image::Clear();
    SetStyle(dui::Style().Position(dui::Position::Absolute)
        .Left(0.f).Top(0.f).Width(0.f).Height(0.f));
    InvalidatePaint();
}

bool PreviewLayer::HandlePointerDown(dui::PointerEvent& ev) {
    if (!visible_) return false;
    ev.handled = true;
    return true;
}

bool PreviewLayer::HandlePointerMove(dui::PointerEvent& ev) {
    if (!visible_) return false;
    ev.handled = true;
    return true;
}

bool PreviewLayer::HandlePointerUp(dui::PointerEvent& ev) {
    if (!visible_) return false;
    ev.handled = true;
    return true;
}

void PreviewLayer::Update(const ImageBuffer& full, const ScreenRect& selection, const dui::Rect& workArea, float windowScale) {
    if (full.width == 0 || full.height == 0 || full.pixels.empty()) return;
    visible_ = true;
    const float fullW = (float)full.width;
    const float fullH = (float)full.height;

    // 选区/工作区边界（DIP，相对桌面左上角）。
    const float selLeft = (selection.left - g_desktop.left) / windowScale;
    const float selRight = (selection.right - g_desktop.left) / windowScale;
    const float selBottom = (selection.bottom - g_desktop.top) / windowScale;

    const float workLeft = (workArea.x - g_desktop.left) / windowScale;
    const float workRight = (workArea.Right() - g_desktop.left) / windowScale;
    const float workTop = (workArea.y - g_desktop.top) / windowScale;

    // 统一等比缩放：宽最多 kPreviewWidth；高最多「选区底边到工作区顶部」的可用距离。
    // 底边锁在选区底边，所以高度预算只能取底边以上的空间——图太长时等比缩小（宽度跟着变窄），
    // 不会把底边往下挪，也不会让顶边冲出屏幕。
    const float availableW = (workArea.w / windowScale) - 2.f * kPreviewMargin;
    const float availableH = selBottom - workTop - kPreviewMargin;
    const float maxW = (std::min)(kPreviewWidth, (std::max)(availableW, 1.f));
    const float scale = (std::min)(maxW / fullW,
                                   (std::max)(availableH, 1.f) / fullH);
    const float previewW = fullW * scale;
    const float previewH = fullH * scale;

    // 水平：选区右侧优先，放不下改左侧，最后夹到工作区边界内。
    const float xLow = workLeft + kPreviewMargin;
    const float xHigh = workRight - kPreviewMargin - previewW;
    float x = selRight + kGap;
    if (x > xHigh) {
        const float leftX = selLeft - kGap - previewW;
        x = (leftX >= xLow) ? leftX : xHigh;
    }
    x = (std::max)(xLow, (std::min)(x, xHigh));

    // 垂直：底边严格锁在选区底边，与截图区域底部保持同一水平线。
    const float y = selBottom - previewH;

    SetStyle(dui::Style().Position(dui::Position::Absolute)
        .Left(x).Top(y).Width(previewW).Height(previewH));

    // 按实际显示尺寸先盒式降采样，避免把整张长图直接塞给纹理后再靠 GPU 两点采样缩小。
    const float fit = (std::min)(previewW * windowScale / fullW, previewH * windowScale / fullH);
    const float downScale = (std::min)(fit, 1.f);
    const int sampleW = (std::max)(1, (std::min)((int)full.width, (int)std::lround(fullW * downScale)));
    const int sampleH = (std::max)(1, (std::min)((int)full.height, (int)std::lround(fullH * downScale)));
    ImageBuffer sampled = DownscaleBox(full, sampleW, sampleH);

    // 喂像素：SetPixels 只更新纹理，需手动标脏。
    SetPixels((uint32_t)sampleW, (uint32_t)sampleH, std::move(sampled.pixels));
    InvalidateLayout();
    InvalidatePaint();
}
