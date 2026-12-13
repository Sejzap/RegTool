// RegTool.cpp
// 编译: cl /EHsc /DUNICODE /D_UNICODE RegTool.cpp /link comctl32.lib advapi32.lib user32.lib
// 建议以管理员身份运行

#define _CRT_SECURE_NO_WARNINGS
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include <cstring>
#ifndef IDI_ICON1
#define IDI_ICON1 101
#endif
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// ---------- 类型表 ----------
struct TypeEntry { const wchar_t* name; DWORD type; };
static const TypeEntry g_types[] = {
    { L"REG_SZ",        REG_SZ        },
    { L"REG_EXPAND_SZ", REG_EXPAND_SZ },
    { L"REG_BINARY",    REG_BINARY    },
    { L"REG_DWORD",     REG_DWORD     },
    { L"REG_QWORD",     REG_QWORD     },
    { L"REG_MULTI_SZ",  REG_MULTI_SZ  },
};
static const int g_typeCount = sizeof(g_types) / sizeof(g_types[0]);

// ---------- 菜单 ID ----------
#define IDM_NEW_KEY     1001
#define IDM_DELETE_KEY  1002
#define IDM_RENAME_KEY  1003
#define IDM_NEW_SZ      1010
#define IDM_NEW_EXPAND  1011
#define IDM_NEW_BINARY  1012
#define IDM_NEW_DWORD   1013
#define IDM_NEW_QWORD   1014
#define IDM_NEW_MULTI   1015
#define IDM_EDIT_VALUE  1020
#define IDM_DELETE_VALUE 1021
#define IDM_RENAME_VALUE 1022
#define IDM_REFRESH     1030
#define ID_PATH_EDIT    1100
#define ID_GO_BTN       1101
#define ID_TREE         1102
#define ID_LIST         1103

// ---------- 全局 ----------
static HWND g_hMain = nullptr, g_hTree = nullptr, g_hList = nullptr, g_hPath = nullptr, g_hGo = nullptr;
static std::wstring g_currentPath;
static WNDPROC g_pathOldProc = nullptr;
static HFONT g_hFont = nullptr;

// ---------- 工具 ----------
static std::wstring Trim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return L"";
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::wstring NormalizeRoot(const std::wstring& s) {
    if (_wcsicmp(s.c_str(), L"HKLM") == 0) return L"HKEY_LOCAL_MACHINE";
    if (_wcsicmp(s.c_str(), L"HKCU") == 0) return L"HKEY_CURRENT_USER";
    if (_wcsicmp(s.c_str(), L"HKCR") == 0) return L"HKEY_CLASSES_ROOT";
    if (_wcsicmp(s.c_str(), L"HKU") == 0) return L"HKEY_USERS";
    if (_wcsicmp(s.c_str(), L"HKCC") == 0) return L"HKEY_CURRENT_CONFIG";
    return s;
}

static HKEY GetRootKey(const std::wstring& name) {
    if (_wcsicmp(name.c_str(), L"HKEY_LOCAL_MACHINE") == 0) return HKEY_LOCAL_MACHINE;
    if (_wcsicmp(name.c_str(), L"HKEY_CURRENT_USER") == 0) return HKEY_CURRENT_USER;
    if (_wcsicmp(name.c_str(), L"HKEY_CLASSES_ROOT") == 0) return HKEY_CLASSES_ROOT;
    if (_wcsicmp(name.c_str(), L"HKEY_USERS") == 0) return HKEY_USERS;
    if (_wcsicmp(name.c_str(), L"HKEY_CURRENT_CONFIG") == 0) return HKEY_CURRENT_CONFIG;
    return nullptr;
}

static HKEY OpenKeyByPath(const std::wstring& path, REGSAM sam) {
    std::wstring p = path;
    size_t pos = p.find(L'\\');
    std::wstring root = (pos == std::wstring::npos) ? p : p.substr(0, pos);
    std::wstring sub = (pos == std::wstring::npos) ? L"" : p.substr(pos + 1);
    HKEY hRoot = GetRootKey(root);
    if (!hRoot) return nullptr;
    HKEY hOut = nullptr;
    if (RegOpenKeyExW(hRoot, sub.empty() ? L"" : sub.c_str(), 0, sam, &hOut) == ERROR_SUCCESS)
        return hOut;
    return nullptr;
}

// ---------- 数据转换 ----------
static std::wstring FormatData(DWORD type, const BYTE* data, DWORD len) {
    wchar_t buf[128];
    switch (type) {
    case REG_SZ:
    case REG_EXPAND_SZ: {
        if (len < sizeof(wchar_t)) return L"";
        DWORD n = len / sizeof(wchar_t);
        const wchar_t* p = (const wchar_t*)data;
        if (n > 0 && p[n - 1] == 0) n--;
        return std::wstring(p, n);
    }
    case REG_DWORD:
        if (len >= 4) {
            DWORD v; memcpy(&v, data, 4);
            swprintf_s(buf, L"0x%08X (%u)", v, v);
            return buf;
        }
        return L"";
    case REG_QWORD:
        if (len >= 8) {
            ULONGLONG v; memcpy(&v, data, 8);
            swprintf_s(buf, L"0x%016llX (%llu)", v, v);
            return buf;
        }
        return L"";
    case REG_MULTI_SZ: {
        std::wstring s;
        const wchar_t* p = (const wchar_t*)data;
        DWORD total = len / sizeof(wchar_t);
        DWORD i = 0; bool first = true;
        while (i < total) {
            std::wstring line;
            while (i < total && p[i] != 0) { line += p[i]; i++; }
            if (line.empty()) break;
            if (!first) s += L"\r\n";
            s += line; first = false;
            i++;
        }
        return s;
    }
    case REG_BINARY:
    default: {
        std::wstring s;
        for (DWORD i = 0; i < len; i++) {
            swprintf_s(buf, L"%02X", data[i]);
            s += buf;
            if (i + 1 < len) s += L' ';
        }
        return s;
    }
    }
}

static bool ParseData(DWORD type, const std::wstring& text, std::vector<BYTE>& out) {
    out.clear();
    switch (type) {
    case REG_SZ:
    case REG_EXPAND_SZ:
        out.assign((const BYTE*)text.c_str(), (const BYTE*)(text.c_str() + text.size() + 1));
        return true;
    case REG_DWORD: {
        wchar_t* end = nullptr;
        DWORD v = wcstoul(text.c_str(), &end, 0);
        out.assign((BYTE*)&v, (BYTE*)&v + 4);
        return true;
    }
    case REG_QWORD: {
        wchar_t* end = nullptr;
        ULONGLONG v = wcstoull(text.c_str(), &end, 0);
        out.assign((BYTE*)&v, (BYTE*)&v + 8);
        return true;
    }
    case REG_BINARY: {
        std::wstring s;
        for (wchar_t c : text) if (!iswspace(c)) s += c;
        if (s.size() % 2 != 0) return false;
        for (size_t i = 0; i < s.size(); i += 2) {
            wchar_t hex[3] = { s[i], s[i + 1], 0 };
            wchar_t* end = nullptr;
            unsigned long v = wcstoul(hex, &end, 16);
            if (end == hex) return false;
            out.push_back((BYTE)v);
        }
        return true;
    }
    case REG_MULTI_SZ: {
        std::vector<std::wstring> lines;
        std::wstring cur;
        for (wchar_t c : text) {
            if (c == L'\r') continue;
            if (c == L'\n') { lines.push_back(cur); cur.clear(); }
            else cur += c;
        }
        lines.push_back(cur);
        for (auto& l : lines) {
            out.insert(out.end(), (const BYTE*)l.c_str(), (const BYTE*)(l.c_str() + l.size() + 1));
        }
        out.push_back(0); out.push_back(0);
        return true;
    }
    }
    return false;
}

static bool ReadValue(const std::wstring& keyPath, const std::wstring& name, DWORD& type, std::vector<BYTE>& data) {
    HKEY hKey = OpenKeyByPath(keyPath, KEY_READ);
    if (!hKey) return false;
    DWORD size = 0;
    LONG r = RegQueryValueExW(hKey, name.c_str(), nullptr, &type, nullptr, &size);
    if (r != ERROR_SUCCESS) { RegCloseKey(hKey); return false; }
    data.assign(size, 0);
    if (size > 0) r = RegQueryValueExW(hKey, name.c_str(), nullptr, &type, data.data(), &size);
    RegCloseKey(hKey);
    data.resize(size);
    return r == ERROR_SUCCESS;
}

static bool WriteValue(const std::wstring& keyPath, const std::wstring& name, DWORD type, const std::vector<BYTE>& data) {
    HKEY hKey = OpenKeyByPath(keyPath, KEY_WRITE);
    if (!hKey) return false;
    LONG r = RegSetValueExW(hKey, name.c_str(), 0, type, data.empty() ? nullptr : data.data(), (DWORD)data.size());
    RegCloseKey(hKey);
    return r == ERROR_SUCCESS;
}

// ---------- 树节点数据 ----------
struct NodeData {
    std::wstring path;
    bool loaded = false;
    NodeData(const std::wstring& p, bool l = false) : path(p), loaded(l) {}
};

static NodeData* GetTreeData(HTREEITEM h) {
    TVITEMW tvi = {};
    tvi.mask = TVIF_PARAM;
    tvi.hItem = h;
    if (TreeView_GetItem(g_hTree, &tvi)) return (NodeData*)tvi.lParam;
    return nullptr;
}

static void AddTreeNode(HTREEITEM parent, const std::wstring& name, const std::wstring& path) {
    // 使用 RegQueryInfoKey 快速预判是否有子键，从而决定是否显示加号
    DWORD subKeysCount = 0;
    HKEY hKey = OpenKeyByPath(path, KEY_READ);
    if (hKey) {
        DWORD subKeys = 0;
        if (RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, &subKeys, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS) {
            subKeysCount = subKeys;
        }
        RegCloseKey(hKey);
    }

    TVINSERTSTRUCTW tvis = {};
    tvis.hParent = parent;
    tvis.hInsertAfter = TVI_LAST;
    tvis.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_CHILDREN;
    tvis.item.pszText = const_cast<LPWSTR>(name.c_str());
    // 如果无子键，可以直接将其标记为已加载
    tvis.item.lParam = (LPARAM)new NodeData(path, subKeysCount == 0);
    tvis.item.cChildren = (subKeysCount > 0) ? 1 : 0;
    HTREEITEM h = TreeView_InsertItem(g_hTree, &tvis);
    if (!h) return;

    if (subKeysCount > 0) {
        // 占位子项
        TVINSERTSTRUCTW ph = {};
        ph.hParent = h;
        ph.hInsertAfter = TVI_LAST;
        ph.item.mask = TVIF_TEXT | TVIF_PARAM;
        ph.item.pszText = const_cast<LPWSTR>(L"");
        ph.item.lParam = (LPARAM)new NodeData(L"", true);
        TreeView_InsertItem(g_hTree, &ph);
    }
}

static void LoadSubKeys(HTREEITEM parent, const std::wstring& path) {
    HKEY hKey = OpenKeyByPath(path, KEY_READ | KEY_ENUMERATE_SUB_KEYS);
    if (!hKey) {
        TVITEMW tvi = {};
        tvi.mask = TVIF_CHILDREN;
        tvi.hItem = parent;
        tvi.cChildren = 0;
        TreeView_SetItem(g_hTree, &tvi);
        return;
    }
    DWORD idx = 0;
    wchar_t name[512];
    DWORD nameLen;
    bool hasChildren = false;
    while (true) {
        nameLen = 512;
        LONG r = RegEnumKeyExW(hKey, idx, name, &nameLen, nullptr, nullptr, nullptr, nullptr);
        if (r == ERROR_NO_MORE_ITEMS) break;
        if (r == ERROR_SUCCESS) {
            std::wstring childPath = path + L"\\" + name;
            AddTreeNode(parent, name, childPath);
            hasChildren = true;
        }
        idx++;
    }
    RegCloseKey(hKey);

    // 如果枚举出来没子项，则清除加号
    TVITEMW tvi = {};
    tvi.mask = TVIF_CHILDREN;
    tvi.hItem = parent;
    tvi.cChildren = hasChildren ? 1 : 0;
    TreeView_SetItem(g_hTree, &tvi);
}

static void BuildTree() {
    TreeView_DeleteAllItems(g_hTree);
    const wchar_t* roots[] = {
        L"HKEY_LOCAL_MACHINE",
        L"HKEY_CURRENT_USER",
        L"HKEY_CLASSES_ROOT",
        L"HKEY_USERS",
        L"HKEY_CURRENT_CONFIG"
    };
    for (auto r : roots) AddTreeNode(TVI_ROOT, r, r);
}

// 强制重新加载某个树节点的所有子项
static void RefreshTreeNode(HTREEITEM item) {
    NodeData* nd = GetTreeData(item);
    if (!nd) return;
    nd->loaded = false;
    HTREEITEM child = TreeView_GetChild(g_hTree, item);
    while (child) {
        TreeView_DeleteItem(g_hTree, child);
        child = TreeView_GetChild(g_hTree, item);
    }
    LoadSubKeys(item, nd->path);
    nd->loaded = true;
    TreeView_Expand(g_hTree, item, TVE_EXPAND);
}

static HTREEITEM FindChildByName(HTREEITEM parent, const std::wstring& name) {
    auto tryFind = [&](HTREEITEM p) -> HTREEITEM {
        HTREEITEM c = TreeView_GetChild(g_hTree, p);
        while (c) {
            wchar_t buf[512];
            TVITEMW tvi = {};
            tvi.mask = TVIF_TEXT;
            tvi.hItem = c;
            tvi.pszText = buf;
            tvi.cchTextMax = 512;
            if (TreeView_GetItem(g_hTree, &tvi) && buf[0] && _wcsicmp(buf, name.c_str()) == 0)
                return c;
            c = TreeView_GetNextSibling(g_hTree, c);
        }
        return nullptr;
        };
    HTREEITEM found = tryFind(parent);
    if (found) return found;
    TreeView_Expand(g_hTree, parent, TVE_EXPAND);
    return tryFind(parent);
}

static void NavigateToPath(const std::wstring& inputPath) {
    std::wstring path = Trim(inputPath);
    if (path.empty()) return;
    while (!path.empty() && path.back() == L'\\') path.pop_back();

    std::vector<std::wstring> parts;
    std::wstring cur;
    for (wchar_t c : path) {
        if (c == L'\\') { if (!cur.empty()) { parts.push_back(cur); cur.clear(); } }
        else cur += c;
    }
    if (!cur.empty()) parts.push_back(cur);
    if (parts.empty()) return;
    parts[0] = NormalizeRoot(parts[0]);

    // 找根
    HTREEITEM item = TreeView_GetRoot(g_hTree);
    HTREEITEM rootItem = nullptr;
    while (item) {
        NodeData* nd = GetTreeData(item);
        if (nd && _wcsicmp(nd->path.c_str(), parts[0].c_str()) == 0) { rootItem = item; break; }
        item = TreeView_GetNextSibling(g_hTree, item);
    }
    if (!rootItem) return;
    item = rootItem;

    for (size_t i = 1; i < parts.size(); i++) {
        HTREEITEM child = FindChildByName(item, parts[i]);
        if (!child) return;
        item = child;
    }
    TreeView_SelectItem(g_hTree, item);
    TreeView_EnsureVisible(g_hTree, item);
    TreeView_Expand(g_hTree, item, TVE_EXPAND);
}

// ---------- 列表 ----------
static std::wstring TypeToString(DWORD type) {
    for (int i = 0; i < g_typeCount; i++) if (g_types[i].type == type) return g_types[i].name;
    if (type == REG_NONE) return L"REG_NONE";
    wchar_t buf[32]; swprintf_s(buf, L"0x%X", type); return buf;
}

static void RefreshValueList() {
    SendMessageW(g_hList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_hList);
    if (g_currentPath.empty()) {
        SendMessageW(g_hList, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(g_hList, nullptr, TRUE);
        return;
    }

    HKEY hKey = OpenKeyByPath(g_currentPath, KEY_READ);
    if (hKey) {
        // 1. 处理默认值置顶
        DWORD size = 0, type = 0;
        LONG r = RegQueryValueExW(hKey, L"", nullptr, &type, nullptr, &size);

        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT;
        lvi.iItem = 0;
        lvi.pszText = const_cast<LPWSTR>(L"(默认)");
        int row = ListView_InsertItem(g_hList, &lvi);

        if (r == ERROR_SUCCESS) {
            std::vector<BYTE> data(size);
            if (size > 0) RegQueryValueExW(hKey, L"", nullptr, &type, data.data(), &size);
            std::wstring ts = TypeToString(type);
            ListView_SetItemText(g_hList, row, 1, const_cast<LPWSTR>(ts.c_str()));
            std::wstring ds = FormatData(type, data.data(), size);
            ListView_SetItemText(g_hList, row, 2, const_cast<LPWSTR>(ds.c_str()));
        }
        else {
            // 不存在默认值
            ListView_SetItemText(g_hList, row, 1, const_cast<LPWSTR>(L"REG_SZ"));
            ListView_SetItemText(g_hList, row, 2, const_cast<LPWSTR>(L"(数值未设置)"));
        }

        // 2. 遍历其余值
        DWORD idx = 0;
        wchar_t nameBuf[16384];
        std::vector<BYTE> dataBuf(4096);
        while (true) {
            DWORD nameLen = 16384;
            DWORD dataLen = (DWORD)dataBuf.size();
            DWORD type = 0;
            LONG r = RegEnumValueW(hKey, idx, nameBuf, &nameLen, nullptr, &type, dataBuf.data(), &dataLen);
            if (r == ERROR_MORE_DATA) {
                dataBuf.resize(dataLen);
                nameLen = 16384;
                dataLen = (DWORD)dataBuf.size();
                r = RegEnumValueW(hKey, idx, nameBuf, &nameLen, nullptr, &type, dataBuf.data(), &dataLen);
            }
            if (r == ERROR_NO_MORE_ITEMS) break;
            if (r == ERROR_SUCCESS) {
                if (nameLen > 0) { // 跳过默认值（已处理）
                    LVITEMW lvi2 = {};
                    lvi2.mask = LVIF_TEXT;
                    lvi2.iItem = ListView_GetItemCount(g_hList);
                    lvi2.pszText = nameBuf;
                    int row2 = ListView_InsertItem(g_hList, &lvi2);
                    std::wstring ts2 = TypeToString(type);
                    ListView_SetItemText(g_hList, row2, 1, const_cast<LPWSTR>(ts2.c_str()));
                    std::wstring ds2 = FormatData(type, dataBuf.data(), dataLen);
                    ListView_SetItemText(g_hList, row2, 2, const_cast<LPWSTR>(ds2.c_str()));
                }
            }
            idx++;
        }
        RegCloseKey(hKey);
    }
    else {
        // 如果连键都无法打开（权限不足），也显示一个默认值
        LVITEMW lvi = {};
        lvi.mask = LVIF_TEXT;
        lvi.iItem = 0;
        lvi.pszText = const_cast<LPWSTR>(L"(默认)");
        int row = ListView_InsertItem(g_hList, &lvi);
        ListView_SetItemText(g_hList, row, 1, const_cast<LPWSTR>(L"REG_SZ"));
        ListView_SetItemText(g_hList, row, 2, const_cast<LPWSTR>(L"(无法访问)"));
    }

    SendMessageW(g_hList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_hList, nullptr, TRUE);
}

static std::wstring GetSelectedValueName() {
    int idx = ListView_GetNextItem(g_hList, -1, LVNI_SELECTED);
    if (idx < 0) return L"";
    wchar_t buf[16384] = { 0 };
    ListView_GetItemText(g_hList, idx, 0, buf, 16384);
    std::wstring s = buf;
    if (s == L"(默认)") return L"";
    return s;
}

// ---------- 值编辑对话框 ----------
struct ValueEditorCtx {
    std::wstring keyPath;
    std::wstring name;
    DWORD type = REG_SZ;
    std::vector<BYTE> data;
    bool isNew = true;
    bool ok = false;
    HWND hWnd = nullptr, hName = nullptr, hType = nullptr, hData = nullptr;
};
static ValueEditorCtx g_vec;

static LRESULT CALLBACK ValueEditorProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hi = GetModuleHandleW(nullptr);
        HWND hLabel1 = CreateWindowExW(0, L"STATIC", L"名称:", WS_CHILD | WS_VISIBLE, 12, 18, 60, 20, hWnd, nullptr, hi, nullptr);
        g_vec.hName = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 78, 15, 400, 24, hWnd, (HMENU)200, hi, nullptr);
        HWND hLabel2 = CreateWindowExW(0, L"STATIC", L"类型:", WS_CHILD | WS_VISIBLE, 12, 53, 60, 20, hWnd, nullptr, hi, nullptr);
        g_vec.hType = CreateWindowExW(WS_EX_CLIENTEDGE, L"COMBOBOX", L"",
            WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL, 78, 50, 220, 200, hWnd, (HMENU)201, hi, nullptr);
        HWND hLabel3 = CreateWindowExW(0, L"STATIC", L"数据:", WS_CHILD | WS_VISIBLE, 12, 88, 60, 20, hWnd, nullptr, hi, nullptr);
        g_vec.hData = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
            12, 108, 466, 290, hWnd, (HMENU)202, hi, nullptr);
        HWND hBtnOK = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            300, 410, 80, 28, hWnd, (HMENU)IDOK, hi, nullptr);
        HWND hBtnCancel = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE,
            396, 410, 80, 28, hWnd, (HMENU)IDCANCEL, hi, nullptr);

        // 统一应用 Microsoft YaHei 字体
        SendMessageW(hLabel1, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(g_vec.hName, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(hLabel2, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(g_vec.hType, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(hLabel3, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(g_vec.hData, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(hBtnOK, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(hBtnCancel, WM_SETFONT, (WPARAM)g_hFont, TRUE);

        for (int i = 0; i < g_typeCount; i++) {
            int idx = (int)SendMessageW(g_vec.hType, CB_ADDSTRING, 0, (LPARAM)g_types[i].name);
            SendMessageW(g_vec.hType, CB_SETITEMDATA, idx, (LPARAM)g_types[i].type);
        }

        if (g_vec.name.empty()) SetWindowTextW(g_vec.hName, L"(默认)");
        else SetWindowTextW(g_vec.hName, g_vec.name.c_str());

        for (int i = 0; i < g_typeCount; i++) {
            if (g_types[i].type == g_vec.type) { SendMessageW(g_vec.hType, CB_SETCURSEL, i, 0); break; }
        }
        std::wstring ds = FormatData(g_vec.type, g_vec.data.empty() ? nullptr : g_vec.data.data(), (DWORD)g_vec.data.size());
        SetWindowTextW(g_vec.hData, ds.c_str());
        if (!g_vec.isNew) { EnableWindow(g_vec.hName, FALSE); EnableWindow(g_vec.hType, FALSE); }
        SetFocus(g_vec.isNew ? g_vec.hName : g_vec.hData);
        return 0;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDOK: {
            wchar_t nameBuf[1024] = { 0 };
            GetWindowTextW(g_vec.hName, nameBuf, 1024);
            std::wstring nameStr = nameBuf;
            if (nameStr == L"(默认)") nameStr.clear();

            int sel = (int)SendMessageW(g_vec.hType, CB_GETCURSEL, 0, 0);
            DWORD type = (DWORD)SendMessageW(g_vec.hType, CB_GETITEMDATA, sel, 0);
            int len = GetWindowTextLengthW(g_vec.hData);
            std::wstring dataStr(len + 1, 0);
            GetWindowTextW(g_vec.hData, &dataStr[0], len + 1);
            dataStr.resize(len);
            std::vector<BYTE> data;
            if (!ParseData(type, dataStr, data)) {
                MessageBoxW(hWnd, L"数据格式错误。\n\n二进制请用十六进制(如: 01 02 AB)，DWORD/QWORD 支持十进制或 0x 十六进制。",
                    L"格式错误", MB_ICONERROR);
                return 0;
            }
            g_vec.name = nameStr;
            g_vec.type = type;
            g_vec.data = data;
            g_vec.ok = true;
            DestroyWindow(hWnd);
            return 0;
        }
        case IDCANCEL:
            DestroyWindow(hWnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hWnd);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

static bool ShowValueEditor(HWND parent, ValueEditorCtx& ctx) {
    g_vec = ctx;
    g_vec.ok = false;

    RECT rc; GetWindowRect(parent, &rc);
    int w = 500, h = 490;
    int x = rc.left + ((rc.right - rc.left) - w) / 2;
    int y = rc.top + ((rc.bottom - rc.top) - h) / 2;

    HWND hDlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"RegValueEditor",
        ctx.isNew ? L"新建值" : L"修改值",
        WS_POPUP | WS_CAPTION | WS_SYSMENU,
        x, y, w, h, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hDlg) return false;
    g_vec.hWnd = hDlg;
    ShowWindow(hDlg, SW_SHOW);
    UpdateWindow(hDlg);
    EnableWindow(parent, FALSE);

    MSG msg;
    while (IsWindow(hDlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    ctx = g_vec;
    return g_vec.ok;
}

// ---------- 注册表操作 ----------
static bool DeleteKeyRecursive(const std::wstring& path) {
    size_t pos = path.find_last_of(L'\\');
    if (pos == std::wstring::npos) return false;
    std::wstring parentPath = path.substr(0, pos);
    std::wstring keyName = path.substr(pos + 1);

    HKEY hKey = OpenKeyByPath(path, DELETE | KEY_ENUMERATE_SUB_KEYS | KEY_READ);
    if (!hKey) return false;
    RegDeleteTreeW(hKey, nullptr);
    RegCloseKey(hKey);

    HKEY hParent = OpenKeyByPath(parentPath, DELETE);
    if (!hParent) return false;
    LONG r = RegDeleteKeyW(hParent, keyName.c_str());
    RegCloseKey(hParent);
    return r == ERROR_SUCCESS;
}

static bool CreateSubKey(const std::wstring& parentPath, const std::wstring& name) {
    HKEY hParent = OpenKeyByPath(parentPath, KEY_CREATE_SUB_KEY | KEY_WRITE | KEY_READ);
    if (!hParent) return false;
    HKEY hNew = nullptr;
    LONG r = RegCreateKeyExW(hParent, name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hNew, nullptr);
    if (r == ERROR_SUCCESS) RegCloseKey(hNew);
    RegCloseKey(hParent);
    return r == ERROR_SUCCESS;
}

static bool CopyKeyRecursive(const std::wstring& srcPath, const std::wstring& dstPath) {
    HKEY hSrc = OpenKeyByPath(srcPath, KEY_READ);
    if (!hSrc) return false;
    size_t pos = dstPath.find_last_of(L'\\');
    std::wstring dstParentPath = dstPath.substr(0, pos);
    std::wstring dstName = dstPath.substr(pos + 1);

    HKEY hParent = OpenKeyByPath(dstParentPath, KEY_CREATE_SUB_KEY | KEY_WRITE | KEY_READ);
    if (!hParent) { RegCloseKey(hSrc); return false; }
    HKEY hDst = nullptr;
    LONG r = RegCreateKeyExW(hParent, dstName.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hDst, nullptr);
    RegCloseKey(hParent);
    if (r != ERROR_SUCCESS) { RegCloseKey(hSrc); return false; }

    // 复制值
    DWORD idx = 0;
    wchar_t nameBuf[16384];
    std::vector<BYTE> dataBuf(4096);
    while (true) {
        DWORD nameLen = 16384;
        DWORD dataLen = (DWORD)dataBuf.size();
        DWORD type = 0;
        LONG r2 = RegEnumValueW(hSrc, idx, nameBuf, &nameLen, nullptr, &type, dataBuf.data(), &dataLen);
        if (r2 == ERROR_MORE_DATA) {
            dataBuf.resize(dataLen);
            nameLen = 16384; dataLen = (DWORD)dataBuf.size();
            r2 = RegEnumValueW(hSrc, idx, nameBuf, &nameLen, nullptr, &type, dataBuf.data(), &dataLen);
        }
        if (r2 == ERROR_NO_MORE_ITEMS) break;
        if (r2 == ERROR_SUCCESS)
            RegSetValueExW(hDst, nameBuf, 0, type, dataBuf.data(), dataLen);
        idx++;
    }
    RegCloseKey(hDst);

    // 复制子键
    idx = 0;
    wchar_t subName[512];
    while (true) {
        DWORD subLen = 512;
        LONG r2 = RegEnumKeyExW(hSrc, idx, subName, &subLen, nullptr, nullptr, nullptr, nullptr);
        if (r2 == ERROR_NO_MORE_ITEMS) break;
        if (r2 == ERROR_SUCCESS)
            CopyKeyRecursive(srcPath + L"\\" + subName, dstPath + L"\\" + subName);
        idx++;
    }
    RegCloseKey(hSrc);
    return true;
}

static bool RenameKey(const std::wstring& oldPath, const std::wstring& newName) {
    size_t pos = oldPath.find_last_of(L'\\');
    if (pos == std::wstring::npos) return false;
    std::wstring parentPath = oldPath.substr(0, pos);
    std::wstring newPath = parentPath + L"\\" + newName;
    if (_wcsicmp(oldPath.c_str(), newPath.c_str()) == 0) return true;
    if (!CopyKeyRecursive(oldPath, newPath)) return false;
    if (!DeleteKeyRecursive(oldPath)) return false;
    return true;
}

static bool RenameValue(const std::wstring& keyPath, const std::wstring& oldName, const std::wstring& newName) {
    HKEY hKey = OpenKeyByPath(keyPath, KEY_READ | KEY_WRITE);
    if (!hKey) return false;
    DWORD type = 0, size = 0;
    if (RegQueryValueExW(hKey, oldName.c_str(), nullptr, &type, nullptr, &size) != ERROR_SUCCESS) {
        RegCloseKey(hKey); return false;
    }
    std::vector<BYTE> data(size);
    if (size > 0 && RegQueryValueExW(hKey, oldName.c_str(), nullptr, &type, data.data(), &size) != ERROR_SUCCESS) {
        RegCloseKey(hKey); return false;
    }
    LONG r = RegSetValueExW(hKey, newName.c_str(), 0, type, data.data(), size);
    if (r == ERROR_SUCCESS) RegDeleteValueW(hKey, oldName.c_str());
    RegCloseKey(hKey);
    return r == ERROR_SUCCESS;
}

// ---------- 简单输入框 ----------
struct InputBoxCtx { std::wstring prompt; std::wstring value; bool ok = false; };
static InputBoxCtx g_ib;

static LRESULT CALLBACK InputBoxProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hi = GetModuleHandleW(nullptr);
        HWND hLabel = CreateWindowExW(0, L"STATIC", g_ib.prompt.c_str(), WS_CHILD | WS_VISIBLE, 12, 12, 360, 20, hWnd, nullptr, hi, nullptr);
        HWND hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_ib.value.c_str(),
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 12, 38, 360, 24, hWnd, (HMENU)300, hi, nullptr);
        HWND hBtnOK = CreateWindowExW(0, L"BUTTON", L"确定", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 210, 78, 75, 28, hWnd, (HMENU)IDOK, hi, nullptr);
        HWND hBtnCancel = CreateWindowExW(0, L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE, 297, 78, 75, 28, hWnd, (HMENU)IDCANCEL, hi, nullptr);

        SendMessageW(hLabel, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(hEdit, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(hBtnOK, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(hBtnCancel, WM_SETFONT, (WPARAM)g_hFont, TRUE);

        SendMessageW(hEdit, EM_SETSEL, 0, -1);
        SetFocus(hEdit);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) {
            wchar_t buf[512] = { 0 };
            GetDlgItemTextW(hWnd, 300, buf, 512);
            g_ib.value = buf;
            g_ib.ok = true;
            DestroyWindow(hWnd);
        }
        else if (LOWORD(wp) == IDCANCEL) {
            DestroyWindow(hWnd);
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hWnd);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

static bool ShowInputBox(HWND parent, const std::wstring& title, const std::wstring& prompt,
    const std::wstring& defVal, std::wstring& outVal) {
    g_ib.prompt = prompt; g_ib.value = defVal; g_ib.ok = false;
    RECT rc; GetWindowRect(parent, &rc);
    int w = 400, h = 150;
    int x = rc.left + ((rc.right - rc.left) - w) / 2;
    int y = rc.top + ((rc.bottom - rc.top) - h) / 2;
    HWND hDlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"RegInputBox", title.c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU, x, y, w, h, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!hDlg) return false;
    ShowWindow(hDlg, SW_SHOW);
    UpdateWindow(hDlg);
    EnableWindow(parent, FALSE);
    MSG msg;
    while (IsWindow(hDlg) && GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(hDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    outVal = g_ib.value;
    return g_ib.ok;
}

// ---------- 路径编辑框的子类化 ----------
static LRESULT CALLBACK PathEditProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KEYDOWN && w == VK_RETURN) {
        wchar_t buf[2048] = { 0 };
        GetWindowTextW(h, buf, 2048);
        NavigateToPath(buf);
        return 0;
    }
    if (m == WM_CHAR && w == L'\r') return 0;
    return CallWindowProcW(g_pathOldProc, h, m, w, l);
}

// ---------- 右键菜单 ----------
static void ShowTreeContextMenu(HWND hWnd, int x, int y) {
    HTREEITEM sel = TreeView_GetSelection(g_hTree);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_NEW_KEY, L"新建项");
    if (sel) {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_RENAME_KEY, L"重命名项");
        AppendMenuW(menu, MF_STRING, IDM_DELETE_KEY, L"删除项");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_REFRESH, L"刷新");
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, x, y, 0, hWnd, nullptr);
    DestroyMenu(menu);
}

static void ShowListContextMenu(HWND hWnd, int x, int y) {
    HMENU menu = CreatePopupMenu();
    HMENU newMenu = CreatePopupMenu();
    AppendMenuW(newMenu, MF_STRING, IDM_NEW_SZ, L"REG_SZ");
    AppendMenuW(newMenu, MF_STRING, IDM_NEW_EXPAND, L"REG_EXPAND_SZ");
    AppendMenuW(newMenu, MF_STRING, IDM_NEW_BINARY, L"REG_BINARY");
    AppendMenuW(newMenu, MF_STRING, IDM_NEW_DWORD, L"REG_DWORD");
    AppendMenuW(newMenu, MF_STRING, IDM_NEW_QWORD, L"REG_QWORD");
    AppendMenuW(newMenu, MF_STRING, IDM_NEW_MULTI, L"REG_MULTI_SZ");
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)newMenu, L"新建值");

    int sel = ListView_GetNextItem(g_hList, -1, LVNI_SELECTED);
    if (sel >= 0) {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, IDM_EDIT_VALUE, L"修改值");

        wchar_t buf[32] = { 0 };
        ListView_GetItemText(g_hList, sel, 0, buf, 32);
        if (_wcsicmp(buf, L"(默认)") != 0) {
            AppendMenuW(menu, MF_STRING, IDM_RENAME_VALUE, L"重命名值");
        }
        AppendMenuW(menu, MF_STRING, IDM_DELETE_VALUE, L"删除值");
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_REFRESH, L"刷新");
    TrackPopupMenu(menu, TPM_RIGHTBUTTON, x, y, 0, hWnd, nullptr);
    DestroyMenu(menu);
}

// ---------- 命令处理 ----------
static void DoNewValue(DWORD type) {
    if (g_currentPath.empty()) { MessageBoxW(g_hMain, L"请先选择注册表项", L"提示", MB_OK); return; }
    ValueEditorCtx ctx;
    ctx.keyPath = g_currentPath;
    ctx.name = L"";
    ctx.type = type;
    ctx.isNew = true;
    if (ShowValueEditor(g_hMain, ctx)) {
        if (!WriteValue(g_currentPath, ctx.name, ctx.type, ctx.data)) {
            MessageBoxW(g_hMain, L"写入失败", L"错误", MB_ICONERROR);
        }
        RefreshValueList();
    }
}

static void DoEditValue() {
    if (g_currentPath.empty()) return;
    std::wstring name = GetSelectedValueName();
    DWORD type = REG_SZ;
    std::vector<BYTE> data;

    bool readSuccess = ReadValue(g_currentPath, name, type, data);
    if (!readSuccess) {
        if (name.empty()) {
            type = REG_SZ;
            data.clear();
        }
        else {
            MessageBoxW(g_hMain, L"读取值失败", L"错误", MB_ICONERROR);
            return;
        }
    }

    ValueEditorCtx ctx;
    ctx.keyPath = g_currentPath;
    ctx.name = name;
    ctx.type = type;
    ctx.data = data;
    ctx.isNew = false;
    if (ShowValueEditor(g_hMain, ctx)) {
        if (!WriteValue(g_currentPath, name, ctx.type, ctx.data))
            MessageBoxW(g_hMain, L"写入失败", L"错误", MB_ICONERROR);
        RefreshValueList();
    }
}

static void DoDeleteValue() {
    std::wstring name = GetSelectedValueName();
    int sel = ListView_GetNextItem(g_hList, -1, LVNI_SELECTED);
    if (sel < 0) return;
    if (MessageBoxW(g_hMain, L"确认删除该值？", L"确认", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
    HKEY hKey = OpenKeyByPath(g_currentPath, KEY_WRITE | KEY_READ);
    if (hKey) {
        RegDeleteValueW(hKey, name.c_str());
        RegCloseKey(hKey);
    }
    RefreshValueList();
}

static void DoRenameValue() {
    int sel = ListView_GetNextItem(g_hList, -1, LVNI_SELECTED);
    if (sel < 0) return;
    std::wstring oldName = GetSelectedValueName();
    if (oldName.empty()) {
        MessageBoxW(g_hMain, L"默认值不能重命名", L"提示", MB_OK);
        return;
    }
    std::wstring newName;
    if (!ShowInputBox(g_hMain, L"重命名值", L"新名称:", oldName, newName)) return;
    if (newName.empty() && !oldName.empty()) {
        MessageBoxW(g_hMain, L"名称不能为空", L"提示", MB_OK);
        return;
    }
    if (!RenameValue(g_currentPath, oldName, newName))
        MessageBoxW(g_hMain, L"重命名失败", L"错误", MB_ICONERROR);
    RefreshValueList();
}

static void DoNewKey() {
    HTREEITEM sel = TreeView_GetSelection(g_hTree);
    if (!sel) return;
    NodeData* nd = GetTreeData(sel);
    if (!nd) return;
    std::wstring name;
    if (!ShowInputBox(g_hMain, L"新建项", L"项名称:", L"", name)) return;
    if (name.empty()) return;
    if (!CreateSubKey(nd->path, name)) {
        MessageBoxW(g_hMain, L"创建失败", L"错误", MB_ICONERROR);
        return;
    }
    RefreshTreeNode(sel);
}

static void DoDeleteKey() {
    HTREEITEM sel = TreeView_GetSelection(g_hTree);
    if (!sel) return;
    NodeData* nd = GetTreeData(sel);
    if (!nd || nd->path.find(L'\\') == std::wstring::npos) {
        MessageBoxW(g_hMain, L"不能删除根键", L"提示", MB_OK);
        return;
    }
    if (MessageBoxW(g_hMain, (L"确认删除项及其所有子项？\n\n" + nd->path).c_str(),
        L"确认", MB_YESNO | MB_ICONWARNING) != IDYES) return;

    HTREEITEM parent = TreeView_GetParent(g_hTree, sel);
    if (!DeleteKeyRecursive(nd->path)) {
        MessageBoxW(g_hMain, L"删除失败", L"错误", MB_ICONERROR);
        return;
    }
    TreeView_DeleteItem(g_hTree, sel);
    if (parent) TreeView_Expand(g_hTree, parent, TVE_EXPAND);
}

static void DoRenameKey() {
    HTREEITEM sel = TreeView_GetSelection(g_hTree);
    if (!sel) return;
    NodeData* nd = GetTreeData(sel);
    if (!nd) return;
    size_t pos = nd->path.find_last_of(L'\\');
    if (pos == std::wstring::npos) { MessageBoxW(g_hMain, L"不能重命名根键", L"提示", MB_OK); return; }
    std::wstring oldName = nd->path.substr(pos + 1);
    std::wstring newName;
    if (!ShowInputBox(g_hMain, L"重命名项", L"新名称:", oldName, newName)) return;
    if (newName.empty() || newName == oldName) return;
    if (!RenameKey(nd->path, newName)) {
        MessageBoxW(g_hMain, L"重命名失败", L"错误", MB_ICONERROR);
        return;
    }
    std::wstring parentPath = nd->path.substr(0, pos);
    std::wstring newPath = parentPath + L"\\" + newName;
    nd->path = newPath;

    // 更新节点文本
    TVITEMW tvi = {};
    tvi.mask = TVIF_TEXT;
    tvi.hItem = sel;
    tvi.pszText = const_cast<LPWSTR>(newName.c_str());
    TreeView_SetItem(g_hTree, &tvi);

    RefreshTreeNode(sel);

    g_currentPath = newPath;
    SetWindowTextW(g_hPath, newPath.c_str());
    RefreshValueList();
}

// ---------- 主窗口 WndProc ----------
static LRESULT CALLBACK MainWndProc(HWND hWnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hi = GetModuleHandleW(nullptr);
        g_hMain = hWnd;

        // 创建 Microsoft YaHei 字体
        g_hFont = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");

        g_hPath = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"HKEY_LOCAL_MACHINE",
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 5, 5, 700, 26, hWnd, (HMENU)ID_PATH_EDIT, hi, nullptr);
        g_pathOldProc = (WNDPROC)SetWindowLongPtrW(g_hPath, GWLP_WNDPROC, (LONG_PTR)PathEditProc);
        SendMessageW(g_hPath, WM_SETFONT, (WPARAM)g_hFont, TRUE);

        g_hGo = CreateWindowExW(0, L"BUTTON", L"转到", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            710, 4, 70, 28, hWnd, (HMENU)ID_GO_BTN, hi, nullptr);
        SendMessageW(g_hGo, WM_SETFONT, (WPARAM)g_hFont, TRUE);

        g_hTree = CreateWindowExW(WS_EX_CLIENTEDGE, WC_TREEVIEWW, L"",
            WS_CHILD | WS_VISIBLE | TVS_HASBUTTONS | TVS_HASLINES | TVS_LINESATROOT,
            0, 35, 250, 600, hWnd, (HMENU)ID_TREE, hi, nullptr);

        g_hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
            WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
            0, 35, 600, 600, hWnd, (HMENU)ID_LIST, hi, nullptr);
        ListView_SetExtendedListViewStyle(g_hList, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

        LVCOLUMNW lvc = {};
        lvc.mask = LVCF_TEXT | LVCF_WIDTH;
        lvc.pszText = const_cast<LPWSTR>(L"名称"); lvc.cx = 200;
        ListView_InsertColumn(g_hList, 0, &lvc);
        lvc.pszText = const_cast<LPWSTR>(L"类型"); lvc.cx = 120;
        ListView_InsertColumn(g_hList, 1, &lvc);
        lvc.pszText = const_cast<LPWSTR>(L"数据"); lvc.cx = 400;
        ListView_InsertColumn(g_hList, 2, &lvc);

        BuildTree();

        // 默认导航到 HKEY_LOCAL_MACHINE
        SetWindowTextW(g_hPath, L"HKEY_LOCAL_MACHINE");
        NavigateToPath(L"HKEY_LOCAL_MACHINE");

        return 0;
    }
    case WM_SIZE: {
        int w = LOWORD(lp);
        int h = HIWORD(lp);
        if (g_hTree && g_hList) {
            MoveWindow(g_hPath, 5, 5, w - 90, 26, TRUE);
            MoveWindow(g_hGo, w - 80, 4, 70, 28, TRUE);
            MoveWindow(g_hTree, 5, 35, w / 3, h - 45, TRUE);
            MoveWindow(g_hList, w / 3 + 10, 35, w - w / 3 - 15, h - 45, TRUE);
        }
        return 0;
    }
    case WM_NOTIFY: {
        LPNMHDR nm = (LPNMHDR)lp;
        if (nm->idFrom == ID_TREE && nm->code == TVN_SELCHANGEDW) {
            LPNMTREEVIEWW ntv = (LPNMTREEVIEWW)lp;
            NodeData* nd = (NodeData*)ntv->itemNew.lParam;
            if (nd) {
                g_currentPath = nd->path;
                SetWindowTextW(g_hPath, g_currentPath.c_str());
                RefreshValueList();

                if (!nd->loaded) {
                    HTREEITEM child = TreeView_GetChild(g_hTree, ntv->itemNew.hItem);
                    if (child) {
                        NodeData* cnd = GetTreeData(child);
                        if (cnd && cnd->path.empty()) {
                            TreeView_DeleteItem(g_hTree, child);
                            LoadSubKeys(ntv->itemNew.hItem, nd->path);
                        }
                    }
                    nd->loaded = true;
                }
            }
        }
        if (nm->idFrom == ID_TREE && nm->code == TVN_ITEMEXPANDINGW) {
            LPNMTREEVIEWW ntv = (LPNMTREEVIEWW)lp;
            NodeData* nd = GetTreeData(ntv->itemNew.hItem);
            if (nd && !nd->loaded) {
                HTREEITEM child = TreeView_GetChild(g_hTree, ntv->itemNew.hItem);
                if (child) {
                    NodeData* cnd = GetTreeData(child);
                    if (cnd && cnd->path.empty()) {
                        TreeView_DeleteItem(g_hTree, child);
                        LoadSubKeys(ntv->itemNew.hItem, nd->path);
                    }
                }
                nd->loaded = true;
            }
        }
        if (nm->idFrom == ID_LIST && nm->code == NM_DBLCLK) {
            DoEditValue();
        }
        return 0;
    }
    case WM_CONTEXTMENU: {
        HWND hFrom = (HWND)wp;
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (hFrom == g_hTree) {
            TVHITTESTINFO tvht = {};
            tvht.pt = pt;
            ScreenToClient(g_hTree, &tvht.pt);
            HTREEITEM hit = TreeView_HitTest(g_hTree, &tvht);
            if (hit) TreeView_SelectItem(g_hTree, hit);
            else if (pt.x == -1 && pt.y == -1) {
                RECT rc; GetWindowRect(g_hTree, &rc);
                pt.x = rc.left + 10; pt.y = rc.top + 10;
            }
            ShowTreeContextMenu(hWnd, pt.x, pt.y);
        }
        else if (hFrom == g_hList) {
            LVHITTESTINFO lvht = {};
            lvht.pt = pt;
            ScreenToClient(g_hList, &lvht.pt);
            int hit = ListView_HitTest(g_hList, &lvht);

            if (hit >= 0) {
                ListView_SetItemState(g_hList, hit, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
            }
            else if (pt.x == -1 && pt.y == -1) {
                RECT rc; GetWindowRect(g_hList, &rc);
                pt.x = rc.left + 10; pt.y = rc.top + 10;
            }
            ShowListContextMenu(hWnd, pt.x, pt.y);
        }
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp);
        switch (id) {
        case ID_GO_BTN: {
            wchar_t buf[2048] = { 0 };
            GetWindowTextW(g_hPath, buf, 2048);
            NavigateToPath(buf);
            break;
        }
        case IDM_NEW_KEY: DoNewKey(); break;
        case IDM_DELETE_KEY: DoDeleteKey(); break;
        case IDM_RENAME_KEY: DoRenameKey(); break;
        case IDM_NEW_SZ: DoNewValue(REG_SZ); break;
        case IDM_NEW_EXPAND: DoNewValue(REG_EXPAND_SZ); break;
        case IDM_NEW_BINARY: DoNewValue(REG_BINARY); break;
        case IDM_NEW_DWORD: DoNewValue(REG_DWORD); break;
        case IDM_NEW_QWORD: DoNewValue(REG_QWORD); break;
        case IDM_NEW_MULTI: DoNewValue(REG_MULTI_SZ); break;
        case IDM_EDIT_VALUE: DoEditValue(); break;
        case IDM_DELETE_VALUE: DoDeleteValue(); break;
        case IDM_RENAME_VALUE: DoRenameValue(); break;
        case IDM_REFRESH:
            if (GetFocus() == g_hList) {
                RefreshValueList();
            }
            else {
                HTREEITEM sel = TreeView_GetSelection(g_hTree);
                if (sel) {
                    RefreshTreeNode(sel);
                }
            }
            break;
        }
        return 0;
    }
    case WM_DESTROY:
        if (g_hFont) {
            DeleteObject(g_hFont);
            g_hFont = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wp, lp);
}

// ---------- 程序入口 ----------
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX icex = { sizeof(icex), ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES };
    InitCommonControlsEx(&icex);

    // 加载图标资源 (如果你有 resource.h，请确保包含了它)
    HICON hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_ICON1));
    if (!hIcon) hIcon = LoadIconW(NULL, IDI_APPLICATION); // 兜底：如果没找到图标用默认的

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

    // 1. 注册主窗口类
    wc.hIcon = hIcon;
    wc.hIconSm = hIcon;
    wc.lpfnWndProc = MainWndProc;
    wc.lpszClassName = L"RegToolMain";
    RegisterClassExW(&wc);

    // ======= 关键修复：这里必须注册其他窗口类，否则新建功能无法弹出 =======
    wc.lpfnWndProc = ValueEditorProc;
    wc.lpszClassName = L"RegValueEditor";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);

    wc.lpfnWndProc = InputBoxProc;
    wc.lpszClassName = L"RegInputBox";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassExW(&wc);
    // =====================================================================

    // 创建主窗口
    HWND hWnd = CreateWindowExW(0, L"RegToolMain", L"注册表工具",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700, nullptr, nullptr, hInstance, nullptr);
    if (!hWnd) return 0;

    // 强制设置窗口图标，保证任务栏、标题栏同步更新
    if (hIcon) {
        SendMessageW(hWnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
        SendMessageW(hWnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
    }

    ShowWindow(hWnd, nCmdShow);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

// 【兼容入口点】解决控制台项目编译报错 LNK2019 无法解析 main
int main() {
    return wWinMain(GetModuleHandleW(nullptr), nullptr, GetCommandLineW(), SW_SHOWDEFAULT);
}