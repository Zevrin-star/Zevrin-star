// instance_pack.cpp —— 实例目录 zip 导入 / 导出实现（自写 zip 读写，无第三方依赖）
#include "instance_pack.h"
#include "core.h"
#include "zipfix.h"

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <string>

namespace rb {
namespace {

// ---------------------------------------------------------------- 基础 IO
bool ReadAllW(const std::wstring& path, std::vector<unsigned char>& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 0) { CloseHandle(h); return false; }
    out.resize((size_t)sz.QuadPart);
    DWORD rd = 0;
    bool ok = true;
    if (!out.empty()) ok = ReadFile(h, out.data(), (DWORD)out.size(), &rd, nullptr) && rd == out.size();
    CloseHandle(h);
    if (!ok) out.clear();
    return ok;
}

bool WriteAllW(const std::wstring& path, const std::vector<unsigned char>& data) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    bool ok = true;
    if (!data.empty()) ok = WriteFile(h, data.data(), (DWORD)data.size(), &wr, nullptr) && wr == data.size();
    CloseHandle(h);
    return ok;
}

// 递归收集目录下所有文件，rel 用 '/' 分隔（相对 srcDir）
void WalkFiles(const std::wstring& dir, const std::wstring& relPrefix,
               std::vector<std::wstring>& rels) {
    std::wstring pat = Join(dir, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(pat.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        std::wstring full = Join(dir, n);
        std::wstring rel = relPrefix.empty() ? n : relPrefix + L"/" + n;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            WalkFiles(full, rel, rels);
        } else {
            rels.push_back(rel);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// ---------------------------------------------------------------- zip 读写小工具
uint16_t Rd16(const std::vector<unsigned char>& b, size_t o) {
    return (uint16_t)(b[o] | (b[o + 1] << 8));
}
uint32_t Rd32(const std::vector<unsigned char>& b, size_t o) {
    return (uint32_t)b[o] | ((uint32_t)b[o + 1] << 8) |
           ((uint32_t)b[o + 2] << 16) | ((uint32_t)b[o + 3] << 24);
}
void Put16(std::vector<unsigned char>& out, uint16_t v) {
    out.push_back((unsigned char)(v & 0xFF)); out.push_back((unsigned char)(v >> 8));
}
void Put32(std::vector<unsigned char>& out, uint32_t v) {
    for (int k = 0; k < 4; ++k) out.push_back((unsigned char)((v >> (8 * k)) & 0xFF));
}

// 归一化并校验归档内路径；非法（绝对路径、.. 穿越）返回 false。
// 成功后 rel 用 '/' 分隔、不带开头的 '/'。
bool SafeArchivePath(const std::wstring& raw, std::wstring& rel, std::wstring& err) {
    rel.clear();
    std::wstring t = raw;
    for (wchar_t& c : t) if (c == L'\\') c = L'/';
    // 去掉开头的斜杠
    size_t b = t.find_first_not_of(L'/');
    if (b == std::wstring::npos) { err = L"压缩包里有空路径条目"; return false; }
    t = t.substr(b);
    std::vector<std::wstring> segs;
    size_t i = 0;
    while (i < t.size()) {
        size_t e = t.find(L'/', i);
        std::wstring seg = t.substr(i, e == std::wstring::npos ? e : e - i);
        if (seg == L".." || seg == L".") {
            err = L"压缩包里包含非法路径（.. 穿越）"; return false;
        }
        if (!seg.empty()) segs.push_back(seg);
        i = (e == std::wstring::npos ? t.size() : e + 1);
    }
    if (segs.empty()) { err = L"压缩包里有空路径条目"; return false; }
    for (size_t k = 0; k < segs.size(); ++k) {
        rel += segs[k];
        if (k + 1 < segs.size()) rel += L'/';
    }
    return true;
}

// 从归档名推一个干净的实例名（未做重名去重）
std::wstring BaseNameFromZip(const std::wstring& zipPath) {
    std::wstring f = FileNameOf(zipPath);
    size_t dot = f.find_last_of(L'.');
    if (dot != std::wstring::npos) f = f.substr(0, dot);
    return f;
}

} // namespace

// ==================================================================== 导出
bool ZipExportInstance(const std::wstring& srcDir, const std::wstring& zipPath,
                       std::wstring& err) {
    err.clear();
    if (!DirExists(srcDir)) { err = L"实例目录不存在"; return false; }

    std::vector<std::wstring> rels;
    WalkFiles(srcDir, L"", rels);

    struct Ent {
        std::string nameUtf8;
        std::vector<unsigned char> data;
        uint32_t crc = 0, size = 0, off = 0;
    };
    std::vector<Ent> ents;
    ents.reserve(rels.size());

    std::vector<unsigned char> out;
    out.reserve(1 << 16);

    for (const std::wstring& rel : rels) {
        std::wstring full = Join(srcDir, rel);
        std::vector<unsigned char> data;
        if (!ReadAllW(full, data)) { err = L"读不到文件：" + rel; return false; }

        Ent e;
        e.nameUtf8 = WideToUtf8(rel);
        e.data.swap(data);
        e.size = (uint32_t)e.data.size();
        e.crc = ZipCrc32(e.data.empty() ? nullptr : e.data.data(), e.data.size());
        e.off = (uint32_t)out.size();

        // 本地文件头
        Put32(out, 0x04034b50u);
        Put16(out, 20);                 // 需要解压版本
        Put16(out, 0x0800);             // 文件名 UTF-8
        Put16(out, 0);                  // STORE
        Put16(out, 0);                  // 时间
        Put16(out, 0x0021);             // 日期 1980-01-01
        Put32(out, e.crc);
        Put32(out, e.size);
        Put32(out, e.size);
        Put16(out, (uint16_t)e.nameUtf8.size());
        Put16(out, 0);                  // extra 长度
        out.insert(out.end(), e.nameUtf8.begin(), e.nameUtf8.end());
        out.insert(out.end(), e.data.begin(), e.data.end());

        ents.push_back(std::move(e));
    }

    uint32_t cdStart = (uint32_t)out.size();
    for (const Ent& e : ents) {
        Put32(out, 0x02014b50u);
        Put16(out, 20);                 // 制作版本
        Put16(out, 20);                 // 需要版本
        Put16(out, 0x0800);
        Put16(out, 0);                  // STORE
        Put16(out, 0);
        Put16(out, 0x0021);
        Put32(out, e.crc);
        Put32(out, e.size);
        Put32(out, e.size);
        Put16(out, (uint16_t)e.nameUtf8.size());
        Put16(out, 0);                  // extra
        Put16(out, 0);                  // 注释
        Put16(out, 0);                  // 起始盘
        Put16(out, 0);                  // 内部属性
        Put32(out, 0);                  // 外部属性
        Put32(out, e.off);
        out.insert(out.end(), e.nameUtf8.begin(), e.nameUtf8.end());
    }
    uint32_t cdSize = (uint32_t)out.size() - cdStart;

    Put32(out, 0x06054b50u);
    Put16(out, 0); Put16(out, 0);
    Put16(out, (uint16_t)ents.size());
    Put16(out, (uint16_t)ents.size());
    Put32(out, cdSize);
    Put32(out, cdStart);
    Put16(out, 0);

    if (!WriteAllW(zipPath, out)) { err = L"写不出导出的 zip（可能是磁盘满或无写入权限）"; return false; }
    return true;
}

// ==================================================================== 导入
bool ZipImportInstance(const std::wstring& zipPath, std::wstring& outName,
                       std::wstring& err) {
    err.clear();
    outName.clear();
    std::vector<unsigned char> file;
    if (!ReadAllW(zipPath, file)) { err = L"读不到这个 zip 文件"; return false; }

    // 找 EOCD
    size_t eocd = 0;
    bool found = false;
    size_t start = file.size() > 65557 ? file.size() - 65557 : 0;
    for (size_t i = file.size() >= 22 ? file.size() - 22 : 0; ; --i) {
        if (Rd32(file, i) == 0x06054b50u) { eocd = i; found = true; break; }
        if (i == start) break;
    }
    if (!found) { err = L"这个文件不是有效的 zip（找不到目录）"; return false; }

    uint16_t count = Rd16(file, eocd + 10);
    uint32_t cdOff = Rd32(file, eocd + 16);
    if (count == 0) { err = L"这个 zip 里没有任何文件"; return false; }

    struct Ent {
        std::wstring name;
        uint16_t method = 0;
        uint32_t crc = 0, csize = 0, usize = 0, localOff = 0;
        bool isDir = false;
    };
    std::vector<Ent> ents;
    size_t p = cdOff;
    for (uint16_t i = 0; i < count; ++i) {
        if (p + 46 > file.size() || Rd32(file, p) != 0x02014b50u) {
            err = L"zip 的目录项坏了"; return false;
        }
        Ent e;
        e.method = Rd16(file, p + 10);
        e.crc = Rd32(file, p + 16);
        e.csize = Rd32(file, p + 20);
        e.usize = Rd32(file, p + 24);
        uint16_t nl = Rd16(file, p + 28), el = Rd16(file, p + 30), cl = Rd16(file, p + 32);
        e.localOff = Rd32(file, p + 42);
        std::string nameUtf8((const char*)file.data() + p + 46, nl);
        e.name = Utf8ToWide(nameUtf8);
        e.isDir = !e.name.empty() && e.name.back() == L'/';
        ents.push_back(std::move(e));
        p += 46 + nl + el + cl;
    }

    // 判断归档是否自带一层根文件夹：所有文件都在同一个子目录里才剥掉；
    // 只要有文件直接在归档根下，就视为平铺结构，不剥层。
    std::wstring root;
    bool rootKnown = false;
    for (const Ent& e : ents) {
        if (e.isDir) continue;
        std::wstring rel;
        if (!SafeArchivePath(e.name, rel, err)) return false;
        size_t slash = rel.find(L'/');
        if (slash == std::wstring::npos) { root.clear(); rootKnown = false; break; }
        std::wstring first = rel.substr(0, slash);
        if (!rootKnown) { root = first; rootKnown = true; }
        else if (first != root) { root.clear(); break; }
    }

    // 实例名：归档根段优先，否则取 zip 文件名
    std::wstring cand = rootKnown && !root.empty() ? root : BaseNameFromZip(zipPath);
    std::wstring safe;
    if (!SanitizeName(cand, safe, err)) safe.clear();
    if (safe.empty()) safe = L"导入实例";

    // 重名去重：base-2、base-3 ...
    std::wstring name = safe;
    for (int k = 2; DirExists(InstanceDir(name)); ++k) name = safe + L"-" + std::to_wstring(k);

    std::wstring destDir = InstanceDir(name);
    if (!EnsureDir(destDir)) { err = L"创建实例目录失败（可能是没有写入权限）"; return false; }

    int extracted = 0;
    for (const Ent& e : ents) {
        std::wstring rel;
        if (!SafeArchivePath(e.name, rel, err)) return false;
        if (!root.empty()) {
            size_t slash = rel.find(L'/');
            if (slash == std::wstring::npos) continue;   // 根段本身
            rel = rel.substr(slash + 1);
        }
        if (rel.empty()) continue;

        std::wstring dest = Join(destDir, rel);
        if (e.isDir) { EnsureDir(dest); continue; }

        // 本地头取压缩数据起点
        if (e.localOff + 30 > file.size() || Rd32(file, e.localOff) != 0x04034b50u) {
            err = L"zip 的本地头部坏了：" + rel; return false;
        }
        uint16_t lnl = Rd16(file, e.localOff + 26), lel = Rd16(file, e.localOff + 28);
        size_t dataAt = e.localOff + 30 + lnl + lel;
        if (dataAt + e.csize > file.size()) { err = L"zip 被截断了：" + rel; return false; }

        std::vector<unsigned char> payload(file.begin() + dataAt,
                                           file.begin() + dataAt + e.csize);
        std::vector<unsigned char> plain;
        if (e.method == 0) {
            plain = std::move(payload);
        } else if (e.method == 8) {
            if (!ZipInflate(payload, plain)) { err = L"解不开压缩条目：" + rel; return false; }
        } else {
            err = L"条目用了不认识的压缩方式：" + rel; return false;
        }
        if (plain.size() != e.usize) { err = L"条目大小对不上：" + rel; return false; }
        if (ZipCrc32(plain.empty() ? nullptr : plain.data(), plain.size()) != e.crc) {
            err = L"条目校验失败（文件可能损坏）：" + rel; return false;
        }

        std::wstring parent = dest;
        size_t slash = parent.find_last_of(L"/\\");
        if (slash != std::wstring::npos) EnsureDir(parent.substr(0, slash));
        if (!WriteAllW(dest, plain)) { err = L"写不出文件：" + rel; return false; }
        ++extracted;
    }

    if (extracted == 0) { err = L"这个 zip 里没有可导入的文件"; return false; }

    // 归档里没带 instance.ini 时补一份最小配置，保证列表能正常识别
    if (!FileExists(InstanceIni(name))) {
        Instance inst;
        inst.name = name;
        inst.version = L"";
        inst.loader = L"Vanilla";
        WriteInstance(inst);
    }

    outName = name;
    return true;
}

} // namespace rb
