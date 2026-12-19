# BackgroundKeys 后台按键助手

Windows C++17 桌面工具，通过 Win32 窗口消息向指定窗口发送按键，不切换前台焦点。

## 使用

1. 打开目标程序，在助手中刷新并选择窗口。默认优先选择目标窗口的焦点控件，也可以选择仅主窗口。
2. 在六行配置中选择不同按键，分别启动单发、连发或持续按住。连发次数填 0 表示不限次数。
3. 使用每行的停止按钮单独松开按键，或在助手窗口中按 Esc 全部停止。切换目标窗口前需要先全部停止。

默认开启错开连发。多个连发键轮流按下，实际间隔可能延长。需要同时按下时可以关闭该选项。

持续按住默认每 1500 毫秒补发一次按下消息，填 0 关闭该行补按。窗口响应超时期间暂停补按，恢复时为启用补按的行重新投递按下消息。部分程序会将补按识别为新的动作。

窗口响应仅表示窗口能处理消息。助手无法读取应用内部按键状态，目标也可能忽略后台消息。权限不一致时，Windows 可能拒绝投递。

## 编译

安装 CMake、MinGW-w64 和 mingw32-make，在项目根目录运行以下 PowerShell 命令。

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
.\build\BackgroundKeys.exe
```

## 测试

测试程序会启动独立的助手实例和测试窗口，验证按键时序、多键并发、停止松键、补按和窗口响应恢复。测试期间请避免切换前台窗口，以免干扰焦点检查。

```powershell
g++ -std=c++17 -DUNICODE -D_UNICODE -static smoke.cpp -o build/smoke.exe
Push-Location build
.\smoke.exe
Get-Content smoke-result.txt
Pop-Location
```
