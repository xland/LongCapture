#include "pch.h"
#include <dwmapi.h>
#include "SelectionLayer.h"

namespace {
constexpr dui::Color kMask = 0x77000000;
}  // namespace

void SelectionLayer::initWindowRects(HWND self) { initWinRects(self); }

void SelectionLayer::highlightAt(dui::Vec2 pos) {
    hoverInit_ = true;
    hoverPos_ = pos;
    highlightWindow(pos);
}

void SelectionLayer::setSelection(ScreenRect r) {
    sel_ = r;
    stage_ = Stage::Locked;   // 定稿后不再让悬停吸附覆盖选区
    InvalidatePaint();
}

void SelectionLayer::OnPaint(dui::graphics::Painter& p, const dui::StyleContext&, float scale) {
    const dui::Vec2 cs = GetWindow()->ClientSizeDip();
    const dui::Rect b{ 0.f, 0.f, cs.x, cs.y };
    const float l = (float)(sel_.left - g_desktop.left) / scale;
    const float t = (float)(sel_.top - g_desktop.top) / scale;
    const float r = (float)(sel_.right - g_desktop.left) / scale;
    const float bo = (float)(sel_.bottom - g_desktop.top) / scale;
    p.FillRoundedRect(dui::Rect{ b.x, b.y, b.w, (std::max)(0.f, t - b.y) }, 0.f, kMask, 1.f, scale);
    p.FillRoundedRect(dui::Rect{ b.x, bo, b.w, (std::max)(0.f, b.y + b.h - bo) }, 0.f, kMask, 1.f, scale);
    p.FillRoundedRect(dui::Rect{ b.x, t, (std::max)(0.f, l - b.x), (std::max)(0.f, bo - t) }, 0.f, kMask, 1.f, scale);
    p.FillRoundedRect(dui::Rect{ r, t, (std::max)(0.f, b.x + b.w - r), (std::max)(0.f, bo - t) }, 0.f, kMask, 1.f, scale);
    if (hasRect()) {
        p.StrokeRoundRect(dui::Rect{ l, t, r - l, bo - t }, 0.f, 2.f, kBlue, scale);
    }
}

bool SelectionLayer::HandlePointerDown(dui::PointerEvent& ev) {
    if (ev.button == dui::PointerButton::Right) {
        ev.handled = true;
        if (onCancel_) onCancel_();
        return true;
    }
    if (stage_ != Stage::Select) return false;
    dragging_ = true;
    moved_ = false;
    SetCapture();
    press_ = ev.pos;
    return true;
}

bool SelectionLayer::HandlePointerMove(dui::PointerEvent& ev) {
    if (stage_ != Stage::Select) return false;
    if (dragging_) {
        if (!moved_ && (std::abs(ev.pos.x - press_.x) > 3.f ||
                        std::abs(ev.pos.y - press_.y) > 3.f)) {
            moved_ = true;
        }
        if (moved_) {
            const ScreenRect next = toScreenRect(press_.x, press_.y, ev.pos.x, ev.pos.y);
            if (next.left != sel_.left || next.top != sel_.top ||
                next.right != sel_.right || next.bottom != sel_.bottom) {
                sel_ = next;
                InvalidatePaint();
            }
        }
    } else {
        if (!hoverInit_) {
            hoverInit_ = true;
            hoverPos_ = ev.pos;
        } else if (ev.pos.x != hoverPos_.x || ev.pos.y != hoverPos_.y) {
            hoverPos_ = ev.pos;
            highlightWindow(ev.pos);
        }
    }
    return true;
}

bool SelectionLayer::HandlePointerUp(dui::PointerEvent& ev) {
    if (stage_ != Stage::Select || !dragging_) return false;
    dragging_ = false;
    if (moved_) {
        sel_ = toScreenRect(press_.x, press_.y, ev.pos.x, ev.pos.y);
        InvalidatePaint();
    }
    if (onSelected_ && hasRect()) onSelected_(sel_);
    return true;
}

ScreenRect SelectionLayer::toScreenRect(float x0, float y0, float x1, float y1) const {
    const float s = scale();
    const long l = g_desktop.left + (long)(std::min(x0, x1) * s);
    const long t = g_desktop.top + (long)(std::min(y0, y1) * s);
    const long r = g_desktop.left + (long)(std::max(x0, x1) * s);
    const long b = g_desktop.top + (long)(std::max(y0, y1) * s);
    return { (std::max)(l, g_desktop.left), (std::max)(t, g_desktop.top),
             (std::min)(r, g_desktop.right), (std::min)(b, g_desktop.bottom) };
}

BOOL CALLBACK SelectionLayer::enumWindow(HWND hwnd, LPARAM lp) {
    auto* ctx = reinterpret_cast<EnumCtx*>(lp);
    if (hwnd == ctx->self) return TRUE;
    if (!IsWindowVisible(hwnd)) return TRUE;
    LONG cloaked = 0;
    DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    if (cloaked) return TRUE;
    RECT rc{};
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rc, sizeof(rc)))) return TRUE;
    if (rc.right - rc.left <= 6 || rc.bottom - rc.top <= 6) return TRUE;
    ctx->out->push_back({
        (std::max)(rc.left, g_desktop.left), (std::max)(rc.top, g_desktop.top),
        (std::min)(rc.right, g_desktop.right), (std::min)(rc.bottom, g_desktop.bottom) });
    return TRUE;
}

void SelectionLayer::initWinRects(HWND self) {
    winRects_.clear();
    EnumCtx ctx{ self, &winRects_ };
    EnumWindows(enumWindow, reinterpret_cast<LPARAM>(&ctx));
}

void SelectionLayer::highlightWindow(dui::Vec2 pos) {
    const float s = scale();
    const long px = g_desktop.left + (long)(pos.x * s);
    const long py = g_desktop.top + (long)(pos.y * s);
    for (const auto& rc : winRects_) {
        if (px > rc.left && py > rc.top && px < rc.right && py < rc.bottom) {
            if (rc.left != sel_.left || rc.top != sel_.top ||
                rc.right != sel_.right || rc.bottom != sel_.bottom) {
                sel_ = rc;
                InvalidatePaint();
            }
            return;
        }
    }
}
