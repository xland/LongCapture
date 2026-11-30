#include "pch.h"
#include "PreviewLayer.h"

namespace {
// 预览容器固定宽度（DIP）与上下留白。
constexpr float kPreviewWidth = 176.f;
constexpr float kPreviewMargin = 8.f;
constexpr float kGap = 10.f;

// 长图缩到预览尺寸时跨度很大，GPU 双线性只看 2x2 邻域仍会保留颗粒感。
// 先在 CPU 按目标显示尺寸做盒式平均，再交给 Image 的线性采样，预览会柔和很多。
ImageBuffer DownscaleBox(const ImageBuffer& src, int dstW, int dstH) {
    ImageBuffer dst;
    dst.w = dstW;
    dst.h = dstH;
    dst.data.assign((size_t)dstW * dstH * 4, 0);
    if (dstW >= src.w && dstH >= src.h) {
        dst.data = src.data;
        return dst;
    }

    std::vector<uint32_t> xmap((size_t)src.w), ymap((size_t)src.h);
    for (int x = 0; x < src.w; ++x) {
        xmap[x] = (uint32_t)((size_t)x * (size_t)dstW / (size_t)src.w);
    }
    for (int y = 0; y < src.h; ++y) {
        ymap[y] = (uint32_t)((size_t)y * (size_t)dstH / (size_t)src.h);
    }

    const size_t outPixels = (size_t)dstW * (size_t)dstH;
    std::vector<uint32_t> counts(outPixels, 0);
    std::vector<uint64_t> sums(outPixels * 4, 0);
    for (int y = 0; y < src.h; ++y) {
        const uint32_t oy = ymap[y];
        const BYTE* s = src.data.data() + (size_t)y * (size_t)src.w * 4;
        uint64_t* d = sums.data() + (size_t)oy * (size_t)dstW * 4;
        for (int x = 0; x < src.w; ++x) {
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
            dst.data[i * 4 + c] = (BYTE)(sums[i * 4 + c] / n);
        }
    }
    return dst;
}
}  // namespace

void PreviewLayer::Clear() {
    visible_ = false;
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

void PreviewLayer::Update(const ImageBuffer& full, const ScreenRect& selection,
                          const dui::Rect& workArea, float windowScale) {
    if (full.w <= 0 || full.h <= 0 || full.data.empty()) return;
    visible_ = true;

    // 预览容器宽度固定；高度按结果图宽高比计算，过高时只收容器高度，
    // 图像本身由 dui::Image 的 contain 绘制保持比例（随图变长自动缩放）。
    const float previewW = kPreviewWidth;
    float previewH = (float)full.h * (previewW / (float)full.w);
    const float availableH = (workArea.h / windowScale) - 2.f * kPreviewMargin;
    if (previewH > availableH && availableH > 0.f) previewH = availableH;

    // 定位：选区右侧优先，右侧空间不足改左侧，都不足仍在右侧（宁可显示不全）。
    const float selLeft = (selection.left - g_desktop.left) / windowScale;
    const float selRight = (selection.right - g_desktop.left) / windowScale;
    const float selBottom = (selection.bottom - g_desktop.top) / windowScale;

    const float workLeft = (workArea.x - g_desktop.left) / windowScale;
    const float workRight = (workArea.Right() - g_desktop.left) / windowScale;

    float x = selRight + kGap;
    if (x + previewW > workRight) {
        const float leftX = selLeft - kGap - previewW;
        if (leftX >= workLeft) x = leftX;
    }
    // 垂直：底边与选区底边严格对齐；顶边超出工作区时宁可显示不全，也不挪动底边。
    const float y = selBottom - previewH;

    SetStyle(dui::Style().Position(dui::Position::Absolute)
        .Left(x).Top(y).Width(previewW).Height(previewH));

    // 按实际显示尺寸先盒式降采样，避免把整张长图直接塞给纹理后再靠 GPU 两点采样缩小。
    const float fit = (std::min)(previewW * windowScale / (float)full.w,
                                 previewH * windowScale / (float)full.h);
    const float downScale = (std::min)(fit, 1.f);
    const int sampleW = (std::max)(1, (std::min)(full.w, (int)std::lround(full.w * downScale)));
    const int sampleH = (std::max)(1, (std::min)(full.h, (int)std::lround(full.h * downScale)));
    ImageBuffer sampled = DownscaleBox(full, sampleW, sampleH);

    // 喂像素：SetPixels 只更新纹理，需手动标脏。
    SetPixels((uint32_t)sampleW, (uint32_t)sampleH, std::move(sampled.data));
    InvalidateLayout();
    InvalidatePaint();
}
