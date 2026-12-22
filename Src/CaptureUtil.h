#pragma once

#include "Common.h"

// 像素缓冲直接复用 DUI 的 DecodedImage（BGRA8 straight alpha、top-down、行紧凑）。
using ImageBuffer = dui::graphics::DecodedImage;

// GDI BitBlt 抓屏。返回 BGRA、top-down、行紧凑像素（步长 width*4）。
ImageBuffer CaptureScreenRect(const ScreenRect& rect);

// 复用 DUI 的 WIC 编码把 BGRA 像素保存为 PNG 文件。
bool SavePng(const std::wstring& path, const ImageBuffer& img);

// 剪贴板：同时写 CF_DIBV5（Office/微信/WPS）与 "PNG" 注册格式（浏览器/Electron）。
void CopyImageToClipboard(const ImageBuffer& img);

// 系统另存为对话框，返回空串表示取消。
std::wstring PickSavePath(HWND owner, const wchar_t* defaultName);

// 以当前时间生成默认文件名（精确到毫秒）。
std::wstring DefaultFileName(const wchar_t* ext);
