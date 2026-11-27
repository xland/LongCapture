#include "pch.h"
#include "Stitch.h"

namespace {

// 匹配比较用的条带高度（物理像素）。
constexpr int kComparisonH = 100;
// 底部条带兜底匹配的置信度门槛。
constexpr double kBottomMatchMinRatio = 0.9;
constexpr double kBottomMatchMaxError = 40000.0;

// 将 BGRA 像素条带转为灰度图。老项目的系数（B*114+G*587+R*299），
// 两帧同变换仍可匹配。
std::vector<BYTE> ToGrayscale(const BYTE* bgra, int width, int height, int stride) {
    std::vector<BYTE> gray((size_t)width * height);
    for (int y = 0; y < height; y++) {
        const BYTE* src = bgra + (size_t)y * stride;
        BYTE* dst = gray.data() + (size_t)y * width;
        for (int x = 0; x < width; x++) {
            dst[x] = (BYTE)((src[x * 4] * 114 + src[x * 4 + 1] * 587 + src[x * 4 + 2] * 299) / 1000);
        }
    }
    return gray;
}

// 在 gray1 中搜索与 gray2 最相似的偏移 y（平均 MSE，避免 y=0 占便宜）。
int FindMostSimilarY(const BYTE* gray1, int gray1H, const BYTE* gray2, int gray2H, int width) {
    const int searchH = gray1H - gray2H + 1;
    if (searchH <= 0) return 0;
    double minAvgError = DBL_MAX;
    int bestY = 0;
    for (int y = 0; y < searchH; y++) {
        double error = 0.0;
        for (int row = 0; row < gray2H; row++) {
            const BYTE* row1 = gray1 + (size_t)(y + row) * width;
            const BYTE* row2 = gray2 + (size_t)row * width;
            for (int x = 0; x < width; x++) {
                const int diff = (int)row1[x] - (int)row2[x];
                error += diff * diff;
            }
        }
        const double avgError = error / gray2H;
        if (avgError < minAvgError) {
            minAvgError = avgError;
            bestY = y;
        }
    }
    return bestY;
}

// 用新旧两帧底部条带反推滚动量，顶部条带（纯色/空白）常规匹配不上时兜底。
int FindScrollByBottomStrip(const BYTE* grayOld, const BYTE* grayNew, int width, int stripH) {
    double minAvgError = DBL_MAX, avgAtZero = DBL_MAX;
    int bestS = 0;
    for (int s = 0; s < stripH; s++) {
        const int rows = stripH - s;
        double error = 0.0;
        for (int r = 0; r < rows; r++) {
            const BYTE* row1 = grayOld + (size_t)(s + r) * width;
            const BYTE* row2 = grayNew + (size_t)r * width;
            for (int x = 0; x < width; x++) {
                const int diff = (int)row1[x] - (int)row2[x];
                error += diff * diff;
            }
        }
        const double avgError = error / rows;
        if (s == 0) avgAtZero = avgError;
        if (avgError < minAvgError) {
            minAvgError = avgError;
            bestS = s;
        }
    }
    if (bestS <= 0) return 0;
    if (minAvgError >= avgAtZero * kBottomMatchMinRatio) return 0;
    if (minAvgError > kBottomMatchMaxError) return 0;
    return bestS;
}

}  // namespace

void Stitch::Begin(const ScreenRect& selection) {
    selection_ = selection;
    imgW_ = (int)selection.width();
    imgH_ = (int)selection.height();
    firstCheck_ = true;
    changeStartY_ = -1;
    reachedLimit_ = false;
    result = CaptureScreenRect(selection);
    prev = result;
}

bool Stitch::Step() {
    if (reachedLimit_ || imgW_ <= 0 || imgH_ <= 0) return false;
    ImageBuffer frame = CaptureScreenRect(selection_);
    if (frame.w != imgW_ || frame.h != imgH_ || frame.data.empty()) return false;

    // 首次：找出前后两帧的像素差异边界（跳过顶部固定栏）。
    if (firstCheck_) {
        changeStartY_ = -1;
        for (int y = 0; y < imgH_; y++) {
            for (int x = 0; x < imgW_; x++) {
                const size_t idx = (size_t)(y * imgW_ + x) * 4;
                if (prev.data[idx] != frame.data[idx] ||
                    prev.data[idx + 1] != frame.data[idx + 1] ||
                    prev.data[idx + 2] != frame.data[idx + 2]) {
                    changeStartY_ = y;
                    break;
                }
            }
            if (changeStartY_ != -1) break;
        }
        if (changeStartY_ == -1) return false;   // 页面还没动
        firstCheck_ = false;
    }

    const int rowPix = imgW_ * 4;
    const int stripH = (std::min)(kComparisonH, imgH_ - changeStartY_);
    if (stripH <= 0) return false;
    const int img1StripH = imgH_ - changeStartY_;

    auto gray1 = ToGrayscale(prev.data.data() + (size_t)changeStartY_ * rowPix, imgW_, img1StripH, rowPix);
    auto gray2 = ToGrayscale(frame.data.data() + (size_t)changeStartY_ * rowPix, imgW_, stripH, rowPix);
    int scroll = FindMostSimilarY(gray1.data(), img1StripH, gray2.data(), stripH, imgW_);
    if (scroll == 0) {
        // 顶部条带没对上：换用底部条带反推。
        auto gray1Bottom = ToGrayscale(prev.data.data() + (size_t)(imgH_ - stripH) * rowPix, imgW_, stripH, rowPix);
        auto gray2Bottom = ToGrayscale(frame.data.data() + (size_t)(imgH_ - stripH) * rowPix, imgW_, stripH, rowPix);
        scroll = FindScrollByBottomStrip(gray1Bottom.data(), gray2Bottom.data(), imgW_, stripH);
    }
    if (scroll == 0) return false;   // 未检测到滚动（帧在变但匹配不出，不拼）

    AppendFrame(frame, scroll);
    return true;
}

void Stitch::AppendFrame(const ImageBuffer& frame, int scroll) {
    const int rowPix = imgW_ * 4;
    const int paintStart = result.h - (imgH_ - scroll - changeStartY_);
    const int newH = paintStart + (imgH_ - changeStartY_);
    ImageBuffer next;
    next.w = imgW_;
    next.h = newH;
    next.data.resize((size_t)rowPix * newH);
    CopyMemory(next.data.data(), result.data.data(), result.data.size());
    for (int row = 0; row < imgH_ - changeStartY_; row++) {
        CopyMemory(next.data.data() + (size_t)(paintStart + row) * rowPix,
                   frame.data.data() + (size_t)(changeStartY_ + row) * rowPix, rowPix);
    }
    result = std::move(next);
    prev = frame;
    if (result.h > kMaxStitchHeight) reachedLimit_ = true;
}
