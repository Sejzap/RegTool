# Win32 注册表工具 (RegTool)

源码路径:RegTool/

一个使用纯 C++ Win32 API 编写的轻量级 Windows 注册表编辑器。

## 功能特性
- 🌲 **树形目录**：完整展示注册表五大根键，支持懒加载，无子项时自动隐藏加号。
- 📝 **值管理**：支持新建、修改、重命名、删除 `REG_SZ`, `REG_EXPAND_SZ`, `REG_BINARY`, `REG_DWORD`, `REG_QWORD`, `REG_MULTI_SZ`。
- 🎯 **默认值置顶**：完美模拟 `regedit`，每个项自动显示 `(默认)` 值并置顶，支持双击编辑。
- 🔍 **路径导航**：顶部地址栏支持直接输入路径（支持 HKLM 等简写）按回车快速跳转。
- 🎨 **现代化 UI**：全面采用 `Microsoft YaHei` 字体，数值自动格式化（十六进制与十进制对照）。
- ⚡ **纯原生**：无任何第三方库依赖，编译体积小，运行速度快。

## 编译说明
1. 使用 Visual Studio 创建一个“控制台应用”或“空项目”。
2. 添加 `RegTool.cpp`。
3. 确保项目字符集设置为 **Unicode**。
4. 链接器 -> 系统 -> 子系统 设置为 **窗口 (/SUBSYSTEM:WINDOWS)**。
5. 编译运行（**建议以管理员身份运行**，否则无法修改 HKLM 部分内容）。

## 快捷键
- `Enter`：在地址栏输入后按回车即可跳转。
- `双击`：双击列表中的值可直接打开编辑框。
- `右键`：树形图或列表均可呼出操作菜单。
程序截图

<img width="980" height="688" alt="display" src="https://github.com/user-attachments/assets/55582c81-b57c-478a-bc37-1911a6f49746" />

在项的右键菜单截图

<img width="133" height="106" alt="right on key" src="https://github.com/user-attachments/assets/335fa870-9295-4b41-9019-c932a9c3c4bf" />

在右侧数值截图

<img width="339" height="136" alt="right on value entry" src="https://github.com/user-attachments/assets/91addf26-5a35-40f4-a103-943c206e953e" />

克隆本仓库到本地:
```bash
git clone https://github.com/Sejzap/RegTool.git
```

[B站作者主页](https://space.bilibili.com/3706964049660691?spm_id_from=333.1007.0.0)
