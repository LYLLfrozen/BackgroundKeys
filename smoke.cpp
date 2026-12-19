#include <windows.h>
#include <cstdio>
#include <string>
#include "ids.h"
int downs, ups, wrong;
int pressed[256]{}, released[256]{};
bool multiTest;
bool overlap;
DWORD spaceLast, maxGap;
int spaceDuringW;
DWORD downAt, duration;
LRESULT CALLBACK mock(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KEYDOWN || m == WM_KEYUP) {
        if (multiTest && w < 256) {
            if (m == WM_KEYDOWN) {
                ++pressed[w];
                if (w == VK_SPACE || w == 'W') {
                    int other = w == VK_SPACE ? 'W' : VK_SPACE;
                    if (pressed[other] > released[other]) overlap=true;
                    if (w == VK_SPACE) {
                        DWORD now=GetMessageTime();
                        if (spaceLast && now-spaceLast>maxGap) maxGap=now-spaceLast;
                        spaceLast=now;
                        if (pressed['W']) ++spaceDuringW;
                    }
                }
            } else ++released[w];
            return 0;
        }
        if (w != 'A') ++wrong;
        if (m == WM_KEYDOWN) {++downs; downAt=GetMessageTime();} else {++ups; duration=DWORD(GetMessageTime())-downAt;}
        return 0;
    }
    return DefWindowProc(h,m,w,l);
}
void pump(int ms) {
    auto end = GetTickCount64() + ms;
    MSG m;
    do {
        while (PeekMessage(&m,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
        Sleep(5);
    } while (GetTickCount64() < end);
}
HWND ui;
DWORD pid;
BOOL CALLBACK findPanel(HWND h, LPARAM) {
    DWORD p;
    GetWindowThreadProcessId(h,&p);
    if (pid == p && GetDlgItem(h, TARGET)) ui = h;
    return TRUE;
}
int main() {
    WNDCLASS c{};
    c.lpfnWndProc = mock;
    c.hInstance = GetModuleHandle(nullptr);
    c.lpszClassName = L"BgTestWindow";
    RegisterClass(&c);
    HWND t = CreateWindow(c.lpszClassName,L"BgTest4751",WS_POPUP,-10000,-10000,50,50,nullptr,nullptr,c.hInstance,nullptr);
    ShowWindow(t,SW_SHOWNOACTIVATE);
    STARTUPINFO si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcess(L"BackgroundKeys.exe",nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi)) return 2;
    pid = pi.dwProcessId;
    for(int i=0;i<100 && !ui;i++) {pump(50); EnumWindows(findPanel,0);}
    if (!ui) {puts("No dialog"); return 3;}
    auto click=[](int id){SendMessage(ui,WM_COMMAND,id,0);};
    click(REFRESH);
    HWND box = GetDlgItem(ui,TARGET);
    std::wstring title = L"[" + std::to_wstring(GetCurrentProcessId()) + L"] BgTest4751";
    int idx = SendMessage(box,CB_FINDSTRINGEXACT,-1,(LPARAM)title.c_str());
    if(idx<0){PostMessage(ui,WM_CLOSE,0,0);puts("No mock");return 4;}
    SendMessage(box,CB_SETCURSEL,idx,0);
    HWND before = GetForegroundWindow();
    click(ONCE);
    pump(350);
    bool focus = before==GetForegroundWindow();
    bool one = downs==1 && ups==1 && duration>=100;
    DWORD measured=duration;
    SendDlgItemMessage(ui,HOLDMS,WM_SETTEXT,0,(LPARAM)L"1000");
    click(ONCE);
    pump(50);
    click(STOPBTN);
    pump(100);
    bool early = downs==2 && ups==2 && duration<900;
    SendDlgItemMessage(ui,HOLDMS,WM_SETTEXT,0,(LPARAM)L"20");
    SendDlgItemMessage(ui,INTERVAL,WM_SETTEXT,0,(LPARAM)L"50");
    SendDlgItemMessage(ui,LIMITBOX,WM_SETTEXT,0,(LPARAM)L"3");
    click(STARTBTN);
    pump(500);
    bool count = downs==5 && ups==5 && !wrong && !IsWindowEnabled(GetDlgItem(ui,STOPBTN));
    SendDlgItemMessage(ui,HOLDBTN,BM_CLICK,0,0);
    pump(1100);
    bool continuous = downs==6 && ups==5 && IsWindowEnabled(GetDlgItem(ui,STOPBTN));
    click(STOPBTN);
    pump(100);
    continuous = continuous && downs==6 && ups==6 && duration>=1000;
    click(HOLDBTN);
    pump(80);
    click(IDCANCEL);
    pump(100);
    continuous = continuous && downs==7 && ups==7;
    multiTest=true;
    auto button=[](int row,int id){SendDlgItemMessage(ui,id+row*ROWSTEP,BM_CLICK,0,0);};
    SendDlgItemMessage(ui,INTERVAL+ROWSTEP,WM_SETTEXT,0,(LPARAM)L"100");
    SendDlgItemMessage(ui,HOLDMS+ROWSTEP,WM_SETTEXT,0,(LPARAM)L"30");
    SendDlgItemMessage(ui,LIMITBOX+ROWSTEP,WM_SETTEXT,0,(LPARAM)L"4");
    button(0,HOLDBTN);
    button(1,STARTBTN);
    button(2,ONCE);
    button(3,HOLDBTN);
    pump(170);
    button(3,STOPBTN);
    pump(400);
    bool multi=pressed['A']==1 && !released['A'] && pressed['B']==4 && released['B']==4 &&
        pressed['C']==1 && released['C']==1 && pressed['D']==1 && released['D']==1;
    SendDlgItemMessage(ui,KEYBOX+4*ROWSTEP,CB_SETCURSEL,0,0);
    button(4,ONCE);
    pump(180);
    multi=multi && pressed['A']==1 && !released['A'];
    SendDlgItemMessage(ui,KEYBOX+4*ROWSTEP,CB_SETCURSEL,4,0);
    for(int i=1;i<ROWCOUNT;i++) button(i,HOLDBTN);
    pump(100);
    SendDlgItemMessage(ui,STOPALL,BM_CLICK,0,0);
    pump(100);
    for(int i='A';i<='F';i++) multi=multi && pressed[i]>0 && released[i]==pressed[i];
    multi=multi && !IsWindowEnabled(GetDlgItem(ui,STOPALL)) && IsWindowEnabled(GetDlgItem(ui,TARGET));
    for(int i=0;i<2;i++) {
        int off=i*ROWSTEP;
        HWND keys=GetDlgItem(ui,KEYBOX+off);
        for(int j=0;j<SendMessage(keys,CB_GETCOUNT,0,0);j++)
            if(SendMessage(keys,CB_GETITEMDATA,j,0)==(i?'W':VK_SPACE)) SendMessage(keys,CB_SETCURSEL,j,0);
        SendDlgItemMessage(ui,INTERVAL+off,WM_SETTEXT,0,(LPARAM)L"200");
        SendDlgItemMessage(ui,HOLDMS+off,WM_SETTEXT,0,(LPARAM)L"70");
        SendDlgItemMessage(ui,LIMITBOX+off,WM_SETTEXT,0,(LPARAM)L"0");
    }
    button(0,STARTBTN);
    pump(25);
    button(1,STARTBTN);
    pump(1450);
    bool pair=spaceDuringW>=5 && pressed['W']>=5 && maxGap<400 && !overlap;
    button(1,STOPBTN);
    pump(60);
    int spaces=pressed[VK_SPACE], ws=pressed['W'];
    pump(450);
    button(0,STOPBTN);
    pump(100);
    pair=pair && pressed[VK_SPACE]>spaces && pressed['W']==ws &&
        released['W']==ws && pressed[VK_SPACE]==released[VK_SPACE];
    bool pairOverlap=overlap;
    DWORD pairGap=maxGap;
    int concurrent=spaceDuringW;
    // Both rows require more time than one interval. Neither may starve.
    for (int i=0;i<2;i++) {
        SendDlgItemMessage(ui,INTERVAL+i*ROWSTEP,WM_SETTEXT,0,(LPARAM)L"100");
        SendDlgItemMessage(ui,HOLDMS+i*ROWSTEP,WM_SETTEXT,0,(LPARAM)L"85");
        SendDlgItemMessage(ui,LIMITBOX+i*ROWSTEP,WM_SETTEXT,0,(LPARAM)L"4");
    }
    int a=pressed[VK_SPACE], b=pressed['W'];
    button(1,STARTBTN);
    button(0,STARTBTN);
    pump(1400);
    bool fair=pressed[VK_SPACE]==a+4 && pressed['W']==b+4 && !overlap &&
        released[VK_SPACE]==a+4 && released['W']==b+4;
    SendDlgItemMessage(ui,STAGGER,BM_CLICK,0,0);
    button(0,STARTBTN);
    button(1,STARTBTN);
    pump(150);
    bool parallel=overlap;
    SendDlgItemMessage(ui,STOPALL,BM_CLICK,0,0);
    pump(80);
    SendDlgItemMessage(ui,STAGGER,BM_CLICK,0,0);
    // The first two rows still select Space and W. Disable retries only for W.
    SendDlgItemMessage(ui,RESEND,WM_SETTEXT,0,(LPARAM)L"200");
    SendDlgItemMessage(ui,RESEND+ROWSTEP,WM_SETTEXT,0,(LPARAM)L"0");
    int initialSpace=pressed[VK_SPACE], initialW=pressed['W'];
    int upSpace=released[VK_SPACE], upW=released['W'];
    button(0,HOLDBTN);
    button(1,HOLDBTN);
    pump(560);
    bool retry=pressed[VK_SPACE]>=initialSpace+3 && pressed['W']==initialW+1 &&
        released[VK_SPACE]==upSpace && released['W']==upW;
    button(0,STOPBTN);
    pump(300);
    retry=retry && released[VK_SPACE]==upSpace+1 && released['W']==upW;
    SendDlgItemMessage(ui,RESEND,WM_SETTEXT,0,(LPARAM)L"5000");
    button(0,HOLDBTN);
    pump(400);
    int prior=pressed[VK_SPACE];
    Sleep(1600); // Stop processing probes, then resume well before the 5s periodic retry.
    pump(450);
    bool recovery=pressed[VK_SPACE]==prior+1 && pressed['W']==initialW+1 &&
        released[VK_SPACE]==upSpace+1 && released['W']==upW;
    SendDlgItemMessage(ui,STOPALL,BM_CLICK,0,0);
    pump(300);
    recovery=recovery && released[VK_SPACE]==upSpace+2 && released['W']==upW+1 &&
        pressed[VK_SPACE]==prior+1;
    SendDlgItemMessage(ui,KEYBOX,CB_SETCURSEL,0,0);
    multiTest=false;
    SendDlgItemMessage(ui,LIMITBOX,WM_SETTEXT,0,(LPARAM)L"0");
    click(STARTBTN);
    pump(100);
    bool started = IsWindowEnabled(GetDlgItem(ui,STOPBTN));
    DestroyWindow(t);
    pump(300);
    bool stopped = !IsWindowEnabled(GetDlgItem(ui,STOPBTN));
    HWND edit = CreateWindow(L"EDIT",L"BgEdit4751",WS_POPUP|ES_AUTOHSCROLL,-10000,-10000,150,50,nullptr,nullptr,c.hInstance,nullptr);
    ShowWindow(edit,SW_SHOWNOACTIVATE);
    click(REFRESH);
    title = L"[" + std::to_wstring(GetCurrentProcessId()) + L"] BgEdit4751";
    idx = SendMessage(box,CB_FINDSTRINGEXACT,-1,(LPARAM)title.c_str());
    if(idx>=0) {
        SendMessage(box,CB_SETCURSEL,idx,0);
        SendMessage(edit,EM_SETSEL,0,-1);
        before=GetForegroundWindow();
        SendDlgItemMessage(ui,ONCE,BM_CLICK,0,0);
        pump(250);
    }
    wchar_t value[32]{};
    GetWindowText(edit,value,32);
    bool typed = !_wcsicmp(value,L"a");
    focus=focus && before==GetForegroundWindow();
    DestroyWindow(edit);
    printf("edit=%d ",typed);
    HWND last = CreateWindow(c.lpszClassName,L"BgTest4751",WS_POPUP,-10000,-10000,50,50,nullptr,nullptr,c.hInstance,nullptr);
    ShowWindow(last,SW_SHOWNOACTIVATE);
    click(REFRESH);
    title = L"[" + std::to_wstring(GetCurrentProcessId()) + L"] BgTest4751";
    idx = SendMessage(box,CB_FINDSTRINGEXACT,-1,(LPARAM)title.c_str());
    int d=downs,u=ups;
    if(idx>=0) {
        SendMessage(box,CB_SETCURSEL,idx,0);
        click(HOLDBTN);
        pump(100);
    }
    PostMessage(ui,WM_CLOSE,0,0);
    pump(250);
    bool closeRelease = downs==d+1 && ups==u+1;
    DestroyWindow(last);
    WaitForSingleObject(pi.hProcess,2000);
    printf("once=%d count=%d focus=%d started=%d autoStop=%d\n",one,count,focus,started,stopped);
    if(auto f=fopen("smoke-result.txt","w")) {fprintf(f,"retry=%d recovery=%d ",retry,recovery); fprintf(f,"fair=%d parallel=%d ",fair,parallel); fprintf(f,"pair=%d spaceDuringW=%d w=%d overlap=%d maxGap=%lu ",pair,concurrent,ws,pairOverlap,pairGap); fprintf(f,"multi=%d ",multi); fprintf(f,"continuous=%d closeRelease=%d ",continuous,closeRelease); fprintf(f,"hold=%lu early=%d ",measured,early); fprintf(f,"edit=%d once=%d count=%d focus=%d started=%d stopped=%d",typed,one,count,focus,started,stopped); fclose(f);}
    return !(retry && recovery && fair && parallel && pair && multi && continuous && closeRelease && early && typed && one && count && focus && started && stopped);
}
