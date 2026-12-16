#pragma once
#include <objbase.h>
#include <gdiplus.h>
#include <string>

namespace pulse {
struct GraphicsSession {
    ULONG_PTR token{};
    Gdiplus::GdiplusStartupInput input;
    GraphicsSession() { Gdiplus::GdiplusStartup(&token, &input, nullptr); }
    ~GraphicsSession() { if (token) Gdiplus::GdiplusShutdown(token); }
};

inline bool lightShell() {
    DWORD light = 0, bytes = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes);
    return light != 0;
}

// A transparent DIB keeps the taskbar material visible through each pill.
// No screen capture, shell hooks or changes to the task button layout.
struct Capsules {
    static constexpr int height = 26;
    int w,h;
    HDC dc;
    HBITMAP image{};
    HGDIOBJ previous{};
    void* bits{};
    bool light,hover;
    float scale;

    Capsules(int dpi, int length, bool hot,int rows=height)
        : w(MulDiv(length,dpi,96)),h(MulDiv(rows,dpi,96)),
          dc(CreateCompatibleDC(nullptr)),light(lightShell()),hover(hot),
          scale(float(dpi)/96.f) {
        BITMAPINFO bmi{};
        auto& b=bmi.bmiHeader;
        b.biSize=sizeof(b);b.biWidth=w;b.biHeight=-h;
        b.biPlanes=1;b.biBitCount=32;b.biCompression=BI_RGB;
        image=CreateDIBSection(dc,&bmi,DIB_RGB_COLORS,&bits,nullptr,0);
        if (image) previous=SelectObject(dc,image);
        if (bits) ZeroMemory(bits,size_t(w)*h*4);
    }
    Capsules(const Capsules&)=delete;
    ~Capsules() {
        if (previous) SelectObject(dc,previous);
        if (image) DeleteObject(image);
        if (dc) DeleteDC(dc);
    }
    void pill(float x,float length,Gdiplus::Color dot,const std::wstring& name,
              const std::wstring& value,bool warning=false,bool left=true,bool right=true,bool net=false,int lane=0) {
        using namespace Gdiplus;
        if (!bits) return;
        Bitmap surface(w,h,w*4,PixelFormat32bppPARGB,static_cast<BYTE*>(bits));
        Graphics g(&surface);
        g.ScaleTransform(scale,scale);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        Color ink=light?Color(255,24,28,34):Color(255,252,252,252);
        SolidBrush bg(light?Color(hover?38:21,0,0,0):Color(hover?45:24,255,255,255));
        SolidBrush accent(dot), label(Color(223,ink.GetR(),ink.GetG(),ink.GetB()));
        SolidBrush number(warning?(light?Color(160,70,0):Color(255,190,35)):ink);
        GraphicsPath outline;
        if(left) outline.AddArc(x,0.f,26.f,26.f,90.f,180.f);
        else outline.AddLine(x,26.f,x,0.f);
        if(right) outline.AddArc(x+length-26.f,0.f,26.f,26.f,270.f,180.f);
        else outline.AddLine(x+length,0.f,x+length,26.f);
        outline.CloseFigure();
        if(lane) g.SetClip(RectF(x,lane==1?0.f:13.f,length,13.f));
        g.FillPath(&bg,&outline);
        if(!left) g.FillRectangle(&label,x,9.f,0.65f,8.f);
        if(!net) g.FillEllipse(&accent,x+8.f,10.f,6.f,6.f);
        FontFamily face(L"Segoe UI");
        Font captionFont(&face,11.5f,FontStyleRegular,UnitPixel);
        Font normal(&face,lane?10.7f:12.f,FontStyleRegular,UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        float start=lane?8.f:net?5.f:18.f;
        RectF area(x+start,lane==2?13.f:0.f,length-start-(lane?9.f:6.f),lane?13.f:26.f);
        g.DrawString(name.c_str(),-1,net?&normal:&captionFont,area,&fmt,net?&accent:&label);
        fmt.SetAlignment(StringAlignmentFar);
        g.DrawString(value.c_str(),-1,&normal,area,&fmt,&number);
    }
    void display(HWND window) {
        if (!bits) return;
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        POINT origin{};
        SIZE size{w,h};
        UpdateLayeredWindow(window,nullptr,nullptr,&size,dc,&origin,0,&blend,ULW_ALPHA);
    }
};
}
