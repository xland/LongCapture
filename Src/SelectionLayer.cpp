#include "pch.h"
#include <dwmapi.h>
#include "SelectionLayer.h"

namespace {
constexpr dui::Color kMask = 0x77000000;
}  // namespace

void SelectionLayer::initWindowRects(HWND self) { initWinRects(self); }
void SelectionLayer::setSelection(ScreenRect r) { sel_ = r; InvalidatePaint(); }

// 按选区边界把整个覆盖窗口切成九宫格：外围八块各对应一个手柄，内部为 Move。
SelectionLayer::Handle SelectionLayer::hitHandle(dui::Vec2 p) const {
    // 框选阶段（locked_=false）始终返回 None：即使悬停高亮吸附到了某个窗口矩形，
    // 按下鼠标也必须走「自由拖拽框选」分支，不能被误判成调整已有选区的手柄。
    if (!locked_) return Handle::None;
    if (!hasRect()) return Handle::None;
    const float s = scale();
    const float l = (float)(sel_.left - g_desktop.left) / s;
    const float t = (float)(sel_.top - g_desktop.top) / s;
    const float r = (float)(sel_.right - g_desktop.left) / s;
    const float b = (float)(sel_.bottom - g_desktop.top) / s;
    const bool left = p.x < l, right = p.x > r;
    const bool top = p.y < t, bottom = p.y > b;
    if (left && top) return Handle::LT;
    if (right && top) return Handle::RT;
    if (left && bottom) return Handle::LB;
    if (right && bottom) return Handle::RB;
    if (top) return Handle::T;
    if (bottom) return Handle::B;
    if (left) return Handle::L;
    if (right) return Handle::R;
    return Handle::Move;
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
    if (locked_) return false;
    if (hasRect()) {
        const Handle h = hitHandle(ev.pos);
        if (h != Handle::None) {
            adjusting_ = h;
            adjustSel_ = sel_;
            press_ = ev.pos;
            sel_ = handleAt(h, ev.pos);
            InvalidatePaint();
            SetCapture();
            if (onAdjust_) onAdjust_(true);
            return true;
        }
    }
    dragging_ = true;
    moved_ = false;
    SetCapture();
    press_ = ev.pos;
    return true;
}

bool SelectionLayer::HandlePointerMove(dui::PointerEvent& ev) {
    if (locked_) return false;
    if (adjusting_ != Handle::None) {
        const ScreenRect n = handleAt(adjusting_, ev.pos);
        if (n.left != sel_.left || n.top != sel_.top ||
            n.right != sel_.right || n.bottom != sel_.bottom) {
            sel_ = n;
            InvalidatePaint();
        }
        return true;
    }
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
    if (adjusting_ != Handle::None) {
        adjusting_ = Handle::None;
        if (onAdjust_) onAdjust_(false);
        return true;
    }
    if (!dragging_) return false;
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

ScreenRect SelectionLayer::handleAt(Handle h, dui::Vec2 pos) const {
    const float s = scale();
    const long px = g_desktop.left + (long)(pos.x * s);
    const long py = g_desktop.top + (long)(pos.y * s);
    ScreenRect n = adjustSel_;
    switch (h) {
        case Handle::Move: {
            const long dx = (long)((pos.x - press_.x) * s);
            const long dy = (long)((pos.y - press_.y) * s);
            n.left += dx; n.right += dx; n.top += dy; n.bottom += dy;
            break;
        }
        case Handle::LT: n.left = px; n.top = py; break;
        case Handle::RT: n.right = px; n.top = py; break;
        case Handle::LB: n.left = px; n.bottom = py; break;
        case Handle::RB: n.right = px; n.bottom = py; break;
        case Handle::T:  n.top = py; break;
        case Handle::B:  n.bottom = py; break;
        case Handle::L:  n.left = px; break;
        case Handle::R:  n.right = px; break;
        default: break;
    }
    n.left = (std::max)(n.left, g_desktop.left); n.top = (std::max)(n.top, g_desktop.top);
    n.right = (std::min)(n.right, g_desktop.right); n.bottom = (std::min)(n.bottom, g_desktop.bottom);
    if (n.right - n.left < 8) {
        if (h == Handle::LT || h == Handle::LB || h == Handle::L) n.left = n.right - 8;
        else n.right = n.left + 8;
    }
    if (n.bottom - n.top < 8) {
        if (h == Handle::LT || h == Handle::RT || h == Handle::T) n.top = n.bottom - 8;
        else n.bottom = n.top + 8;
    }
    return n;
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
