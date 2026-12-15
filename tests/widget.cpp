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
    mini=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,
        cls.lpszClassName,L"",WS_POPUP,-20000,-20000,1,1,nullptr,nullptr,cls.hInstance,nullptr);
    assert(strip && mini);
    Preferences p;
    p.toggle(1);p.toggle(0);
    assert(p.mask==1);
    std::swap(p.order[0],p.order[5]);
    prefs.restore(0,0);
    assert(prefs.mask==3 && prefs.order[0]==0);
    prefs.restore(127,p.packed());
    assert(prefs.order==p.order);
    chooseMetrics(115);
    assert(limited && shown==32 && bandWidth==110);
    prefs={};
    widget=true;
    checked=true;
    inventory={true,{{L"Demo",true},{L"Other",false}}};
    sample.vm=Number(3)*1024*1024*1024;
    for (int density:{96,144,192}) {
        dpi=density;
        for (bool expanded:{false,true}) {
            prefs.mask=expanded?15:3;
            chooseMetrics(1024);
            assert(!limited && bandWidth==prefs.length());
            drawStrip();
            ShowWindow(strip,SW_SHOWNOACTIVATE);
            RECT before{},after{};
            GetWindowRect(strip,&before);
            assert(before.right-before.left==MulDiv(expanded?340:172,dpi,96));
            assert(before.bottom-before.top==MulDiv(Capsules::height,dpi,96));
            assert(SendMessageW(strip,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE);
            SendMessageW(strip,WM_MOUSEMOVE,0,MAKELPARAM(12,12));
            assert(stripHot && IsWindowVisible(strip));
            preview();
            assert(IsWindowVisible(mini));
            assert(SendMessageW(mini,WM_MOUSEACTIVATE,0,0)==MA_NOACTIVATE);
            UpdateWindow(mini);
            assert(miniUI.hit(MAKELPARAM(24*dpi/96,165*dpi/96))==Tasks);
            SendMessageW(strip,WM_MOUSELEAVE,0,0);
            assert(!stripHot && IsWindowVisible(strip));
            assert(IsWindowVisible(mini));
            dismiss();
            assert(!IsWindowVisible(mini));
            GetWindowRect(strip,&after);
            assert(EqualRect(&before,&after));
        }
    }
    DestroyWindow(mini);
    DestroyWindow(strip);
    std::cout << "Widget hover and DPI tests passed\n";
}
