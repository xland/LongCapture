#include "pch.h"
#include <wincodec.h>
#include <shobjidl.h>
#include "DUI/DUI.h"
#include "CaptureUtil.h"

using Microsoft::WRL::ComPtr;

namespace {

bool EncodePng(IStream* stream, const ImageBuffer& img) {
    if (img.w <= 0 || img.h <= 0 || img.data.empty()) return false;
    const UINT rowBytes = (UINT)img.w * 4;
    const UINT imgBytes = rowBytes * (UINT)img.h;
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(factory.GetAddressOf())))) return false;
    ComPtr<IWICBitmapEncoder> encoder;
    if (FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.GetAddressOf()))) return false;
    if (FAILED(encoder->Initialize(stream, WICBitmapEncoderNoCache))) return false;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(encoder->CreateNewFrame(frame.GetAddressOf(), nullptr))) return false;
    if (FAILED(frame->Initialize(nullptr))) return false;
    if (FAILED(frame->SetSize((UINT)img.w, (UINT)img.h))) return false;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&fmt)) || !IsEqualGUID(fmt, GUID_WICPixelFormat32bppBGRA)) return false;
    // WIC 的 WritePixels 要非 const BYTE*；缓冲区本身是本函数私有副本，强转安全。
    if (FAILED(frame->WritePixels((UINT)img.h, rowBytes, imgBytes,
                                  const_cast<BYTE*>(img.data.data())))) return false;
    if (FAILED(frame->Commit())) return false;
    return SUCCEEDED(encoder->Commit());
}

}  // namespace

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
    out.w = w;
    out.h = h;
    out.data.resize((size_t)w * 4 * h);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;   // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    GetDIBits(hMem, hBmp, 0, h, out.data.data(), &bmi, DIB_RGB_COLORS);
    // GDI 从 32bpp BI_RGB 位图抓来的 alpha 全 0；PNG/WIC 与直 alpha 纹理都按真值处理，
    // 必须补成不透明，否则预览整片异常透明、存盘/剪贴板也错。
    for (size_t i = 3; i < out.data.size(); i += 4) out.data[i] = 255;
    SelectObject(hMem, old);
    DeleteObject(hBmp);
    DeleteDC(hMem);
    ReleaseDC(nullptr, hScreen);
    return out;
}

bool SavePng(const std::wstring& path, const ImageBuffer& img) {
    if (path.empty()) return false;
    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(factory.GetAddressOf())))) return false;
    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(stream.GetAddressOf()))) return false;
    if (FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) return false;
    return EncodePng(stream.Get(), img);
}

void CopyImageToClipboard(const ImageBuffer& img) {
    if (img.w <= 0 || img.h <= 0 || img.data.empty()) return;
    const DWORD rowBytes = (DWORD)img.w * 4;
    const DWORD imgBytes = rowBytes * (DWORD)img.h;

    // 1) PNG 编码到内存流
    ComPtr<IStream> pngStream;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, pngStream.GetAddressOf()))) return;
    if (!EncodePng(pngStream.Get(), img)) return;
    STATSTG stat{};
    if (FAILED(pngStream->Stat(&stat, STATFLAG_NONAME))) return;
    const SIZE_T pngSize = (SIZE_T)stat.cbSize.QuadPart;
    if (pngSize == 0) return;
    HGLOBAL hPngSrc{ nullptr };
    if (FAILED(GetHGlobalFromStream(pngStream.Get(), &hPngSrc)) || !hPngSrc) return;
    auto srcPtr = GlobalLock(hPngSrc);
    if (!srcPtr) return;
    HGLOBAL hPng = GlobalAlloc(GMEM_MOVEABLE, pngSize);
    if (!hPng) { GlobalUnlock(hPngSrc); return; }
    auto dstPtr = GlobalLock(hPng);
    if (!dstPtr) { GlobalUnlock(hPngSrc); GlobalFree(hPng); return; }
    CopyMemory(dstPtr, srcPtr, pngSize);
    GlobalUnlock(hPng);
    GlobalUnlock(hPngSrc);

    // 2) CF_DIBV5（带 alpha）
    HGLOBAL hDibV5 = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPV5HEADER) + imgBytes);
    if (!hDibV5) { GlobalFree(hPng); return; }
    auto pv5 = static_cast<BYTE*>(GlobalLock(hDibV5));
    if (!pv5) { GlobalFree(hDibV5); GlobalFree(hPng); return; }
    auto bv5 = reinterpret_cast<BITMAPV5HEADER*>(pv5);
    *bv5 = {};
    bv5->bV5Size = sizeof(BITMAPV5HEADER);
    bv5->bV5Width = img.w;
    bv5->bV5Height = -img.h;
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
    CopyMemory(pv5 + sizeof(BITMAPV5HEADER), img.data.data(), imgBytes);
    GlobalUnlock(hDibV5);

    // 3) 写入剪切板
    if (!OpenClipboard(nullptr)) {
        GlobalFree(hDibV5);
        GlobalFree(hPng);
        return;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_DIBV5, hDibV5)) GlobalFree(hDibV5);
    const UINT cfPng = RegisterClipboardFormatW(L"PNG");
    if (cfPng == 0 || !SetClipboardData(cfPng, hPng)) GlobalFree(hPng);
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
