#include "pch.h"
#include "DUI/Core/Clipboard.h"
#include "CaptureUtil.h"

ImageBuffer CaptureScreenRect(const ScreenRect& rect) {
    ImageBuffer out;
    const int w = (int)rect.width(), h = (int)rect.height();
    if (w <= 0 || h <= 0) return out;
    HDC hScreen = GetDC(nullptr);
    if (!hScreen) return out;
    HDC hMem = CreateCompatibleDC(hScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hScreen, w, h);
    HGDIOBJ old = SelectObject(hMem, hBmp);
    BitBlt(hMem, 0, 0, w, h, hScreen, (int)rect.left, (int)rect.top, SRCCOPY);
    out.width = (uint32_t)w;
    out.height = (uint32_t)h;
    out.pixels.resize((size_t)w * 4 * h);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;   // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    GetDIBits(hMem, hBmp, 0, h, out.pixels.data(), &bmi, DIB_RGB_COLORS);
    // GDI 从 32bpp BI_RGB 位图抓来的 alpha 全 0；PNG/WIC 与直 alpha 纹理都按真值处理，
    // 必须补成不透明，否则预览整片异常透明、存盘/剪贴板也错。
    for (size_t i = 3; i < out.pixels.size(); i += 4) out.pixels[i] = 255;
    SelectObject(hMem, old);
    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(nullptr, hScreen);
    return out;
}

bool SavePng(const std::wstring& path, const ImageBuffer& img) {
    if (path.empty() || img.width == 0 || img.height == 0 || img.pixels.empty()) return false;
    return dui::graphics::SaveImageFile(path.c_str(), img,
                                        dui::graphics::ImageEncodeFormat::Png);
}

void CopyImageToClipboard(const ImageBuffer& img) {
    if (img.width == 0 || img.height == 0 || img.pixels.empty()) return;
    const DWORD rowBytes = (DWORD)img.width * 4;
    const DWORD imgBytes = rowBytes * (DWORD)img.height;

    // 1) PNG：复用 DUI 的 WIC 编码，注册格式 PNG 供浏览器 / Electron 读取。
    std::vector<uint8_t> png;
    if (!dui::graphics::EncodePng(img, png) || png.empty()) return;
    if (!dui::Clipboard::WriteFormat("image/png", png.data(), (uint32_t)png.size())) return;

    // 2) CF_DIBV5（带 alpha）：Office / 微信 / WPS 读取。DUI Clipboard::WriteImage
    // 会先 EmptyClipboard，不能在其后再调（会清掉刚写入的 PNG）；这里直接在已写入
    // PNG 的剪贴板上追加 DIBV5 格式。
    HGLOBAL hDibV5 = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPV5HEADER) + imgBytes);
    if (!hDibV5) return;
    auto pv5 = static_cast<BYTE*>(GlobalLock(hDibV5));
    if (!pv5) { GlobalFree(hDibV5); return; }
    auto bv5 = reinterpret_cast<BITMAPV5HEADER*>(pv5);
    *bv5 = {};
    bv5->bV5Size = sizeof(BITMAPV5HEADER);
    bv5->bV5Width = (LONG)img.width;
    bv5->bV5Height = -(LONG)img.height;
    bv5->bV5Planes = 1;
    bv5->bV5BitCount = 32;
    bv5->bV5Compression = BI_BITFIELDS;
    bv5->bV5SizeImage = imgBytes;
    bv5->bV5RedMask = 0x00FF0000;
    bv5->bV5GreenMask = 0x0000FF00;
    bv5->bV5BlueMask = 0x000000FF;
    bv5->bV5AlphaMask = 0xFF000000;
    bv5->bV5CSType = LCS_sRGB;
    bv5->bV5Intent = LCS_GM_GRAPHICS;
    CopyMemory(pv5 + sizeof(BITMAPV5HEADER), img.pixels.data(), imgBytes);
    GlobalUnlock(hDibV5);

    if (!OpenClipboard(nullptr)) { GlobalFree(hDibV5); return; }
    if (!SetClipboardData(CF_DIBV5, hDibV5)) GlobalFree(hDibV5);
    CloseClipboard();
}

std::wstring DefaultFileName(const wchar_t* ext) {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t name[48];
    swprintf_s(name, L"%04u%02u%02u%02u%02u%02u%03u.%s",
        (unsigned)st.wYear, (unsigned)st.wMonth, (unsigned)st.wDay,
        (unsigned)st.wHour, (unsigned)st.wMinute, (unsigned)st.wSecond,
        (unsigned)st.wMilliseconds, ext);
    return name;
}

std::wstring PickSavePath(HWND owner, const wchar_t* defaultName) {
    static const dui::FileTypeFilter filters[] = { { L"PNG 图片", L"*.png" } };
    dui::SaveFileOptions options{};
    options.title = L"保存长截图";
    options.initialPath = defaultName;
    options.filters = filters;
    options.defaultExtension = L"png";
    auto result = dui::SaveFile(owner, options);
    if (!result.IsOk()) return {};
    return result.Value();
}
