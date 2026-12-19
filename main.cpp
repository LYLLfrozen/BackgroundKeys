#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <sstream>
#include <string>
#include <vector>
#include "ids.h"

using std::wstring;
using std::to_wstring;

struct Window {
    HWND handle{};
    DWORD pid{}, tid{};
    bool valid() const {
        DWORD current{};
        return handle && GetWindowThreadProcessId(handle, &current) == tid && current == pid;
    }
};
static Window identify(HWND h) {
    Window w{h};
    w.tid = GetWindowThreadProcessId(h, &w.pid);
    return w;
}

static HWND panel;
static std::vector<Window> windows;
static Window target, receiver;
static bool elevated;
static wstring startup;

static HWND item(int id) { return GetDlgItem(panel, id); }
static void status(const wstring& s) { SetDlgItemText(panel, STATUSBOX, s.c_str()); }
static int selection(int id) { return int(SendMessage(item(id), CB_GETCURSEL, 0, 0)); }
static void selectRow(int id, int index) { SendMessage(item(id), CB_SETCURSEL, index, 0); }
static void add(int id, const wstring& name, UINT data = 0) {
    auto row = SendMessage(item(id), CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
    if (row >= 0) SendMessage(item(id), CB_SETITEMDATA, row, data);
}

static BOOL CALLBACK collect(HWND h, LPARAM) {
    Window w = identify(h);
    if (!IsWindowVisible(h) || w.pid == GetCurrentProcessId()) return TRUE;
    wchar_t title[512]{};
    if (!GetWindowText(h, title, 512)) return TRUE;
    add(TARGET, L"[" + to_wstring(w.pid) + L"] " + title, UINT(windows.size()));
    windows.push_back(w);
    return TRUE;
}

static Window selectedWindow() {
    auto n = SendMessage(item(TARGET), CB_GETITEMDATA, selection(TARGET), 0);
    return size_t(n) < windows.size() ? windows[n] : Window{};
}

static void refresh() {
    Window old = selectedWindow();
    SendMessage(item(TARGET), CB_RESETCONTENT, 0, 0);
    windows.clear();
    EnumWindows(collect, 0);
    for (size_t i = 0; i < windows.size(); ++i)
        if (old.handle == windows[i].handle && old.valid()) selectRow(TARGET, int(i));
    status(windows.empty() ? L"未发现窗口，请打开目标程序后刷新。" :
           selection(TARGET) < 0 ? L"请选择目标窗口，建议先发送一次测试。" : L"已刷新窗口列表。");
}

static void initKeys(int box, int index) {
    for (UINT k = 'A'; k <= 'Z'; ++k) add(box, wstring(1, wchar_t(k)), k);
    for (UINT k = '0'; k <= '9'; ++k) add(box, wstring(1, wchar_t(k)), k);
    for (UINT i = 0; i < 24; ++i) add(box, L"F" + to_wstring(i + 1), VK_F1 + i);
    for (UINT i = 0; i < 10; ++i) add(box, L"小键盘 " + to_wstring(i), VK_NUMPAD0 + i);
    struct Entry { const wchar_t* name; UINT code; };
    const Entry keys[] = {
        {L"空格 Space",VK_SPACE},{L"回车 Enter",VK_RETURN},{L"Esc",VK_ESCAPE},
        {L"Tab",VK_TAB},{L"退格 Backspace",VK_BACK},{L"删除 Delete",VK_DELETE},
        {L"左 ←",VK_LEFT},{L"上 ↑",VK_UP},{L"右 →",VK_RIGHT},{L"下 ↓",VK_DOWN},
        {L"Home",VK_HOME},{L"End",VK_END},{L"Page Up",VK_PRIOR},{L"Page Down",VK_NEXT},
        {L"Insert",VK_INSERT},{L"-",VK_OEM_MINUS},{L"=",VK_OEM_PLUS},
        {L",",VK_OEM_COMMA},{L".",VK_OEM_PERIOD},{L"/",VK_OEM_2},
        {L";",VK_OEM_1},{L"'",VK_OEM_7},{L"[",VK_OEM_4},{L"]",VK_OEM_6},
        {L"\\",VK_OEM_5},{L"反引号",VK_OEM_3}
    };
    for (auto e : keys) add(box, e.name, e.code);
    selectRow(box, index);

}

enum class Mode { Idle, Once, Repeat, Hold };
struct Row {
    Mode mode = Mode::Idle;
    UINT key{}, bits{}, interval{}, duration{}, limit{};
    ULONGLONG sent{}, nextDown{}, nextUp{};
    bool held{};
    UINT resendMs{};
    ULONGLONG nextRefresh{}, refreshes{};
    int offset{};
    int id(int base) const { return base + offset; }
    bool active() const { return mode != Mode::Idle; }
    void label(const wstring& s) const { SetDlgItemText(panel, id(ROWSTATE), s.c_str()); }
    void controls() const {
        EnableWindow(item(id(RESEND)), !active());
        EnableWindow(item(id(STOPBTN)), active());
        for (int base : {KEYBOX, INTERVAL, HOLDMS, LIMITBOX, ONCE, STARTBTN, HOLDBTN})
            EnableWindow(item(id(base)), !active());
    }
};
static Row rows[ROWCOUNT];
// One outstanding probe per target. Ignore late replies after stop/restart.
struct Health {
    ULONG_PTR pending{};
    ULONGLONG started{}, nextProbe{};
    bool stalled{}, replied{}, online{};
};
static Health health;
static ULONG_PTR serial;
static void CALLBACK probeReply(HWND hwnd, UINT, ULONG_PTR token, LRESULT) {
    if (hwnd == receiver.handle && token == health.pending) health.replied = true;
}
static void monitor(ULONGLONG now) {
    if (health.pending) {
        if (health.replied) {
            if (health.stalled || now - health.started >= 900) {
                for (auto& row : rows)
                    if (row.mode == Mode::Hold && row.held && row.resendMs) row.nextRefresh = now;
            }
            if (!health.online) SetDlgItemText(panel, HEALTH, L"窗口有响应");
            health.online = true;
            health.stalled = health.replied = false;
            health.pending = 0;
        } else {
            if (!health.stalled && now - health.started >= 900) {
                health.stalled = true;
                health.online = false;
                SetDlgItemText(panel, HEALTH, L"窗口响应超时，暂停补按");
            }
            return;
        }
    }
    if (now < health.nextProbe) return;
    health.started = now;
    health.nextProbe = now + 300;
    health.pending = ++serial;
    if (!SendMessageCallback(receiver.handle, WM_NULL, 0, 0, probeReply, health.pending)) {
        health.pending = 0;
        health.online = false;
        SetDlgItemText(panel, HEALTH, L"无法检测窗口响应");
    }
}
static ULONGLONG repeatReady;
static bool stagger() { return IsDlgButtonChecked(panel, STAGGER) == BST_CHECKED; }
static bool running() {
    for (auto& row : rows) if (row.active()) return true;
    return false;
}
static void syncPanel() {
    bool busy = running();
    if (!busy) {
        KillTimer(panel, 1);
        repeatReady = 0;
        health = {};
        SetDlgItemText(panel, HEALTH, L"窗口监测未启动");
    }
    for (int id : {TARGET, REFRESH, ROUTE, STAGGER}) EnableWindow(item(id), !busy);
    EnableWindow(item(ELEVATE), !busy && !elevated);
    EnableWindow(item(STOPALL), busy);
}
static bool validReceiver() {
    return target.valid() && receiver.valid() &&
        (receiver.handle == target.handle || IsChild(target.handle, receiver.handle));
}
static void finish(Row& row, const wstring& state) {
    row.mode = Mode::Idle;
    row.held = false;
    row.label(state);
    row.controls();
    syncPanel();
}
static bool release(Row& row) {
    if (!row.held) return true;
    if (!validReceiver() || !PostMessage(receiver.handle, WM_KEYUP, row.key, row.bits | 0xc0000000u)) {
        finish(row, L"松开失败");
        status(L"松开消息投递失败，请检查目标窗口。");
        return false;
    }
    row.held = false;
    if (row.mode == Mode::Repeat && stagger()) repeatReady = GetTickCount64() + 16;
    ++row.sent;
    return true;
}
static void stop(Row& row) {
    if (row.active() && release(row)) finish(row, L"已停止");
}
static void stopAll() {
    status(L"已停止全部按键。");
    for (auto& row : rows) stop(row);
}
static void advance(Row& row, ULONGLONG now) {
    if (!row.active()) return;
    if (row.held) {
        if (row.mode == Mode::Hold) {
            if (!row.resendMs || health.stalled || now < row.nextRefresh) return;
            row.nextRefresh = now + row.resendMs;
            // A fresh down restores a lost press without lifting any held key.
            if (PostMessage(receiver.handle, WM_KEYDOWN, row.key, row.bits))
                row.label(L"补按 " + to_wstring(++row.refreshes));
            else row.label(L"补按失败");
            return;
        }
        if (now < row.nextUp) return;
        if (!release(row)) return;
    } else {
        if (now < row.nextDown) return;
        if (!PostMessage(receiver.handle, WM_KEYDOWN, row.key, row.bits)) {
            DWORD error = GetLastError();
            finish(row, L"发送失败");
            status(error == ERROR_ACCESS_DENIED ? (elevated ? L"目标拒绝消息（错误 5）。" : L"拒绝访问，请尝试以管理员身份重启。") :
                L"按下消息投递失败，错误码 " + to_wstring(error));
            return;
        }
        row.held = true;
        row.nextDown = now + row.interval;
        row.nextUp = now + row.duration;
        if (row.mode == Mode::Hold) {
            row.nextRefresh = now + row.resendMs;
            row.refreshes = 0;
            return row.label(L"按住中");
        }
        if (row.duration) return row.label(row.mode == Mode::Once ? L"单发中" : L"连发 " + to_wstring(row.sent + 1));
        if (!release(row)) return;
    }
    if (row.limit && row.sent >= row.limit) finish(row, L"完成 " + to_wstring(row.sent));
    else row.label(L"连发 " + to_wstring(row.sent));
}
static void tick() {
    if (!running()) return;
    if (!validReceiver()) {
        for (auto& row : rows) if (row.active()) finish(row, L"目标失效");
        return status(L"目标窗口或控件已失效，已全部停止。");
    }
    auto now = GetTickCount64();
    monitor(now);
    if (!stagger()) {
        for (auto& row : rows) advance(row, now);
        return;
    }
    // Release due keys first. Only repeat presses share the queue.
    for (auto& row : rows)
        if (row.mode != Mode::Repeat || row.held) advance(row, now);
    if (now < repeatReady) return;
    Row* due = nullptr;
    for (auto& row : rows) {
        if (row.mode != Mode::Repeat) continue;
        if (row.held) return;
        if (row.nextDown <= now && (!due || row.nextDown < due->nextDown)) due = &row;
    }
    if (due) advance(*due, now);
}
static void beginSend(Row& row, Mode mode) {
    if (row.active()) return;
    if (!running()) {
        target = selectedWindow();
        if (!target.valid()) return status(L"请刷新并选择有效的目标窗口。");
        receiver = target;
        GUITHREADINFO info{sizeof(GUITHREADINFO)};
        if (selection(ROUTE) == 0 && GetGUIThreadInfo(target.tid, &info) && IsChild(target.handle, info.hwndFocus)) {
            Window child = identify(info.hwndFocus);
            if (child.pid == target.pid) receiver = child;
        }
    }
    if (!validReceiver()) return status(L"目标已失效，请刷新。");
    int box = row.id(KEYBOX);
    if (selection(box) < 0) return status(L"请选择按键。");
    row.key = UINT(SendMessage(item(box), CB_GETITEMDATA, selection(box), 0));
    for (auto& other : rows)
        if (other.active() && other.key == row.key)
            return status(L"该按键正在第 " + to_wstring(other.offset / ROWSTEP + 1) + L" 行运行，请先停止该行。");
    BOOL ok{};
    row.limit = 1;
    if (mode == Mode::Hold) {
        row.resendMs = GetDlgItemInt(panel, row.id(RESEND), &ok, FALSE);
        if (!ok || (row.resendMs && row.resendMs < 100) || row.resendMs > 60000)
            return status(L"补按间隔需为 100 到 60000 毫秒，填 0 关闭补按。");
    } else {
        row.duration = GetDlgItemInt(panel, row.id(HOLDMS), &ok, FALSE);
        if (!ok || row.duration > 60000) return status(L"按住时长需在 0 到 60000 毫秒之间。");
    }
    if (mode == Mode::Repeat) {
        row.interval = GetDlgItemInt(panel, row.id(INTERVAL), &ok, FALSE);
        if (!ok || row.interval < 20 || row.interval > 3600000) return status(L"连发间隔需在 20 到 3600000 毫秒之间。");
        if (row.duration >= row.interval) return status(L"按住时长必须小于连发间隔。");
        row.limit = GetDlgItemInt(panel, row.id(LIMITBOX), &ok, FALSE);
        if (!ok) return status(L"请输入有效次数，0 表示不限。");
    }
    if (!running()) {
        if (!SetTimer(panel, 1, 10, nullptr)) return status(L"无法启动定时器。");
        SetDlgItemText(panel, HEALTH, L"正在检测窗口响应…");
    }
    UINT scan = MapVirtualKeyEx(row.key, MAPVK_VK_TO_VSC_EX, GetKeyboardLayout(receiver.tid));
    row.bits = 1u | ((scan & 255u) << 16) | ((scan >> 8) == 0xe0 ? 1u << 24 : 0);
    row.mode = mode;
    row.sent = 0;
    row.nextDown = GetTickCount64();
    row.controls();
    syncPanel();
    status(L"窗口响应仅表示能处理消息，无法确认游戏内按键状态。");
    if (mode == Mode::Repeat && stagger()) {
        row.label(L"等待连发");
        tick();
    } else advance(row, GetTickCount64());
}
static void restartElevated() {
    if (running() || elevated) return;
    wchar_t path[32768]{};
    if (!GetModuleFileName(nullptr, path, 32768)) return status(L"无法获取程序路径。");
    Window w = selectedWindow();
    std::wostringstream args;
    args << reinterpret_cast<UINT_PTR>(w.handle) << L' ' << w.pid << L' ' << w.tid << L' ' << selection(ROUTE);
    for (auto& row : rows) {
        args << L' ' << selection(row.id(KEYBOX));
        for (int id : {INTERVAL, HOLDMS, LIMITBOX}) args << L' ' << GetDlgItemInt(panel, row.id(id), nullptr, FALSE);
    }
    args << L' ' << stagger();
    for (auto& row : rows) args << L' ' << GetDlgItemInt(panel, row.id(RESEND), nullptr, FALSE);
    auto result = ShellExecute(panel, L"runas", path, args.str().c_str(), nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) > 32) EndDialog(panel, 0);
    else status(L"管理员重启已取消或未成功，当前设置已保留。");
}
static void initPermissions() {
    HANDLE token{};
    TOKEN_ELEVATION elevation{};
    DWORD size{};
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        if (GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size))
            elevated = elevation.TokenIsElevated != 0;
        CloseHandle(token);
    }
    if (elevated) {
        SetWindowText(panel, L"后台按键助手（管理员）");
        SetDlgItemText(panel, ELEVATE, L"已使用管理员权限");
    } else SendMessage(item(ELEVATE), BCM_SETSHIELD, 0, TRUE);
    std::wistringstream in(startup);
    UINT_PTR handle;
    DWORD pid, tid;
    int route;
    if (!(in >> handle >> pid >> tid >> route) || route < 0 || route > 1) return;
    selectRow(ROUTE, route);
    for (auto& row : rows) {
        int k;
        if (!(in >> k) || k < 0 || k >= SendMessage(item(row.id(KEYBOX)), CB_GETCOUNT, 0, 0)) return;
        selectRow(row.id(KEYBOX), k);
        for (int id : {INTERVAL, HOLDMS, LIMITBOX}) {
            UINT value;
            if (!(in >> value)) return;
            SetDlgItemInt(panel, row.id(id), value, FALSE);
        }
    }
    bool enabled;
    if (in >> enabled) CheckDlgButton(panel, STAGGER, enabled ? BST_CHECKED : BST_UNCHECKED);
    for (auto& row : rows) {
        UINT value;
        if (in >> value) SetDlgItemInt(panel, row.id(RESEND), value, FALSE);
    }
    for (size_t i = 0; i < windows.size(); ++i) {
        auto w = windows[i];
        if (w.handle == reinterpret_cast<HWND>(handle) && w.pid == pid && w.tid == tid && w.valid()) {
            selectRow(TARGET, int(i));
            status(L"已恢复目标和各行配置，请手动启动。");
            break;
        }
    }
}

static INT_PTR CALLBACK dialog(HWND h, UINT msg, WPARAM wp, LPARAM) {
    switch (msg) {
    case WM_INITDIALOG:
        panel = h;
        CheckDlgButton(h, STAGGER, BST_CHECKED);
        add(ROUTE, L"自动（优先焦点控件）");
        add(ROUTE, L"仅主窗口");
        selectRow(ROUTE, 0);
        for (int i = 0; i < ROWCOUNT; ++i) {
            auto& row = rows[i];
            row.offset = i * ROWSTEP;
            initKeys(row.id(KEYBOX), i);
            SetDlgItemInt(h, row.id(INTERVAL), 1000, FALSE);
            SetDlgItemInt(h, row.id(HOLDMS), 120, FALSE);
            SetDlgItemInt(h, row.id(RESEND), 1500, FALSE);
            SetDlgItemInt(h, row.id(LIMITBOX), 0, FALSE);
            row.controls();
        }
        refresh();
        initPermissions();
        syncPanel();
        return TRUE;
    case WM_COMMAND:
        if (HIWORD(wp) != BN_CLICKED) return FALSE;
        switch (LOWORD(wp)) {
        case ELEVATE: restartElevated(); break;
        case REFRESH: if (!running()) refresh(); break;
        case STOPALL: stopAll(); break;
        case IDCANCEL: if (running()) stopAll(); else EndDialog(h, 0); break;
        default:
            for (auto& row : rows) {
                switch (int(LOWORD(wp)) - row.offset) {
                case ONCE: beginSend(row, Mode::Once); return TRUE;
                case STARTBTN: beginSend(row, Mode::Repeat); return TRUE;
                case HOLDBTN: beginSend(row, Mode::Hold); return TRUE;
                case STOPBTN: stop(row); return TRUE;
                }
            }
            return FALSE;
        }
        return TRUE;
    case WM_TIMER:
        if (wp == 1) tick();
        return TRUE;
    case WM_CLOSE:
        stopAll();
        EndDialog(h, 0);
        return TRUE;
    }
    return FALSE;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    startup = args;
    InitCommonControls();
    return int(DialogBox(instance, MAKEINTRESOURCE(PANEL), nullptr, dialog));
}
