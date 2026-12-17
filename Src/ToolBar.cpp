#include "pch.h"
#include "ToolBar.h"
#include "MainApp.h"

namespace {

constexpr float kToolBarHeight = 32.f;
constexpr dui::Color kMutedInk = 0xFF4E5969;
constexpr dui::Color kHoverBackground = 0xFFE8F3FF;

static const dui::Style kIconBtn = dui::Style()
    .Height(kToolBarHeight).Width(kToolBarHeight)
    .Padding(0.f).Margin(0.f)
    .FlexDirection(dui::FlexDirection::Row)
    .JustifyContent(dui::Justify::Center).AlignItems(dui::Align::Center)
    .Color(kMutedInk).Cursor(dui::Cursor::Hand).FlexShrink(0.f);
bool CaptureExclusionSupported() {
    OSVERSIONINFOW vi{ sizeof(vi) };
    auto rtl = reinterpret_cast<LONG(WINAPI*)(OSVERSIONINFOW*)>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    return rtl != nullptr && rtl(&vi) == 0 && vi.dwBuildNumber >= 19041;
}

}  // namespace

ToolBar::ToolBar()
    : dui::Window(dui::WindowOptions{
          .title = L"LongCapture ToolBar", .width = 96.f, .height = kToolBarHeight,
          .frameless = true, .transparent = true, .center = false, .resizable = false,
          .doubleClickMaximize = false, .topmost = true, .toolWindow = true, .noActivate = true,
          .corner = dui::WindowCorner::NoRound }) {
}

void ToolBar::excludeFromCapture() {
    if (!CaptureExclusionSupported()) return;   // 低版本 Win10 工具条被截到也可接受
    SetWindowDisplayAffinity(NativeHandle(), WDA_EXCLUDEFROMCAPTURE);
}

void ToolBar::rebuild() {
    for (dui::Element* child : std::vector<dui::Element*>(Root()->Children())) {
        Root()->RemoveChild(child);
    }
    Root()->SetStyle(dui::Style().FlexDirection(dui::FlexDirection::Row)
        .AlignItems(dui::Align::Center).Background(kPanel).Height(kToolBarHeight).Gap(0.f));

    auto addButton = [this](dui::IconName name, dui::Color hoverInk, std::function<void()> fn,
                            float fontSize = 16.f) {
        dui::Panel* button = Root()->AddChild<dui::Panel>(
            dui::Style::Derive(kIconBtn)
                .When(dui::State::Hover, dui::Style()
                    .Color(hoverInk).Background(kHoverBackground).CornerRadius(4.f)));
        dui::Icon* icon = button->AddChild<dui::Icon>(dui::Style());
        icon->SetFontSize(fontSize);
        icon->SetIcon(name);
        button->OnClick([fn](dui::PointerEvent&) { fn(); });
    };
    addButton(dui::IconName::Save, kBlue, [this] { host_->onSave(); });
    addButton(dui::IconName::Paste, kBlue, [this] { host_->onCopy(); });
    addButton(dui::IconName::Close, kRed, [this] { host_->onCancel(); }, 14.f);
}

void ToolBar::reflow() {
    dui::RunLayout(Root(), { 4096.f, kToolBarHeight }, Scale());
    widthDip_ = (std::max)(48.f, std::ceil(Root()->Measured().x));
    Resize(widthDip_, kToolBarHeight);
}

void ToolBar::show() {
    rebuild();
    reflow();
    SetTopmost(true);
    Show();
}

void ToolBar::position(const ScreenRect& sel) {
    const dui::ScreenInfo scr = dui::Screen::FromPoint(
        (float)((sel.left + sel.right) / 2), (float)((sel.top + sel.bottom) / 2));
    const dui::Rect work = scr.workAreaPx;
    const long toolW = (long)std::ceil(dui::Screen::DipToPx(scr, widthDip_));
    const long toolH = (long)std::ceil(dui::Screen::DipToPx(scr, kToolBarHeight));
    const long gap = (std::max)(2L, (long)std::ceil(dui::Screen::DipToPx(scr, 6.f)) - 2L);

    const long right = (std::min)(sel.right, (long)work.Right());
    long x = right - toolW;
    x = (std::clamp)(x, (long)work.x, (std::max)((long)work.x, (long)work.Right() - toolW));

    // 优先右下；下方不足改右上；上下都不足则覆盖在选区上方右侧（利于拼接）。
    long y = sel.bottom + gap;
    if (y + toolH > work.Bottom()) {
        y = sel.top - gap - toolH;
        if (y < work.y) y = sel.top;   // 上方也不够：覆盖选区上方右侧（y = 选区顶）
    }
    y = (std::clamp)(y, (long)work.y, (std::max)((long)work.y, (long)work.Bottom() - toolH));

    SetBoundsPx({ (float)x, (float)y, (float)toolW, (float)toolH });
}
