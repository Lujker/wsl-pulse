// Exercise our own window procedure off screen, without interacting with Explorer.
#include "../src/pulse.cpp"
#include <cassert>
#include <iostream>

int main() {
    GraphicsSession graphics;
    assert(graphics.token);
    WNDCLASSW cls{};
    cls.hInstance=GetModuleHandleW(nullptr);
    cls.lpfnWndProc=procedure;
    cls.lpszClassName=L"PulseTestOnly";
    assert(RegisterClassW(&cls));
    strip=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        cls.lpszClassName,L"",WS_POPUP,-20000,-20000,1,1,nullptr,nullptr,cls.hInstance,nullptr);
    assert(strip);
    widget=true;
    checked=true;
    inventory={true,{{L"Demo",true},{L"Other",false}}};
    sample.vm=Number(3)*1024*1024*1024;
    for (int density:{96,144,192}) {
        dpi=density;
        for (bool expanded:{false,true}) {
            showHost=expanded;
            drawStrip();
            ShowWindow(strip,SW_SHOWNOACTIVATE);
            RECT before{},after{};
            GetWindowRect(strip,&before);
            assert(before.right-before.left==MulDiv(Capsules::width(expanded),dpi,96));
            assert(before.bottom-before.top==MulDiv(Capsules::height,dpi,96));
            assert(SendMessageW(strip,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE);
            SendMessageW(strip,WM_MOUSEMOVE,0,MAKELPARAM(12,12));
            assert(stripHot && IsWindowVisible(strip));
            SendMessageW(strip,WM_MOUSELEAVE,0,0);
            assert(!stripHot && IsWindowVisible(strip));
            GetWindowRect(strip,&after);
            assert(EqualRect(&before,&after));
        }
    }
    DestroyWindow(strip);
    std::cout << "Widget hover and DPI tests passed\n";
}
