// zipfix.cpp —— 自写 raw inflate + zip 读取/重写
// 用途：Forge / NeoForge 的安装器把库地址写死在 jar 里的 install_profile.json、version.json，
//       国内直连 maven.neoforged.net 会超时。这里把这两条 JSON 换成镜像地址，再原样打回 jar。
// 其余条目（安装器自己的 class 文件）按原始压缩字节照抄，不会被改动。
#include "zipfix.h"

#include <stdio.h>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace rb {
namespace {

// ---------------------------------------------------------------- 基础 IO
#ifdef _WIN32
std::wstring WideFromUtf8(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = (int)s.size();
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), n, &w[0], n);
    return w;
}
#endif

bool ReadAll(const std::string& path, std::vector<unsigned char>& out) {
#ifdef _WIN32
    FILE* f = _wfopen(WideFromUtf8(path).c_str(), L"rb");
#else
    FILE* f = fopen(path.c_str(), "rb");
#endif
    if (!f) return false;
    long sz = -1;
    if (fseek(f, 0, SEEK_END) == 0) sz = ftell(f);
    if (sz <= 0) { fclose(f); out.clear(); return sz == 0; }
    rewind(f);                                  // 回到文件开头再读
    out.resize((size_t)sz);
    size_t rd = fread(out.data(), 1, out.size(), f);
    fclose(f);
    return rd == out.size();
}

bool WriteAll(const std::string& path, const std::vector<unsigned char>& data) {
#ifdef _WIN32
    FILE* f = _wfopen(WideFromUtf8(path).c_str(), L"wb");
#else
    FILE* f = fopen(path.c_str(), "wb");
#endif
    if (!f) return false;
    bool ok = true;
    if (!data.empty()) ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f);
    return ok;
}

// ---------------------------------------------------------------- CRC32
uint32_t Crc32(const unsigned char* p, size_t n) {
    static uint32_t tab[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            tab[i] = c;
        }
        init = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = tab[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

// ---------------------------------------------------------------- inflate（puff 风格）
struct BitIn { const unsigned char* p; size_t n, pos; uint32_t buf; int cnt; };

int Bits(BitIn& s, int need) {
    if (need == 0) return 0;
    while (s.cnt < need) {
        if (s.pos >= s.n) return -1;
        s.buf |= (uint32_t)s.p[s.pos++] << s.cnt;
        s.cnt += 8;
    }
    int v = (int)(s.buf & ((1u << need) - 1));
    s.buf >>= need;
    s.cnt -= need;
    return v;
}

struct Huff {
    short count[16];
    short symbol[320];
};

void BuildHuff(Huff* h, const short* len, int n) {
    for (int i = 0; i < 16; ++i) h->count[i] = 0;
    for (int i = 0; i < n; ++i) h->count[len[i]]++;
    short offs[16];
    offs[1] = 0;
    for (int l = 1; l < 15; ++l) offs[l + 1] = (short)(offs[l] + h->count[l]);
    for (int i = 0; i < n; ++i)
        if (len[i]) h->symbol[offs[len[i]]++] = (short)i;
}

int DecodeSym(BitIn& s, const Huff* h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; ++len) {
        int b = Bits(s, 1);
        if (b < 0) return -1;
        code |= b;
        int cnt = h->count[len];
        if (code - first < cnt) return h->symbol[index + (code - first)];
        index += cnt;
        first = (first + cnt) << 1;
        code <<= 1;
    }
    return -1;
}

const short LBASE[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
const short LEXT[29]  = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
const short DBASE[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
const short DEXT[30]  = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

int InflateCodes(BitIn& s, Huff* lencode, Huff* distcode, std::vector<unsigned char>& out) {
    for (;;) {
        int sym = DecodeSym(s, lencode);
        if (sym < 0) return -1;
        if (sym < 256) {
            out.push_back((unsigned char)sym);
        } else if (sym == 256) {
            return 0;
        } else {
            sym -= 257;
            if (sym >= 29) return -1;
            int len = LBASE[sym];
            int e = LEXT[sym];
            if (e) { int b = Bits(s, e); if (b < 0) return -1; len += b; }
            int ds = DecodeSym(s, distcode);
            if (ds < 0 || ds >= 30) return -1;
            long dist = DBASE[ds];
            int de = DEXT[ds];
            if (de) { int b = Bits(s, de); if (b < 0) return -1; dist += b; }
            if (dist <= 0 || (size_t)dist > out.size()) return -1;
            size_t from = out.size() - (size_t)dist;
            for (int i = 0; i < len; ++i) out.push_back(out[from + i]);
        }
    }
}

bool InflateRaw(const std::vector<unsigned char>& in, std::vector<unsigned char>& out) {
    BitIn s{in.data(), in.size(), 0, 0, 0};
    Huff lencode{}, distcode{};
    for (;;) {
        int last = Bits(s, 1);
        if (last < 0) return false;
        int type = Bits(s, 2);
        if (type < 0) return false;

        if (type == 0) {                       // 不压缩块
            s.buf = 0; s.cnt = 0;              // 对齐到字节
            unsigned len = 0, nlen = 0;
            if (s.pos + 4 > s.n) return false;
            len  = (unsigned)s.p[s.pos] | ((unsigned)s.p[s.pos + 1] << 8);
            nlen = (unsigned)s.p[s.pos + 2] | ((unsigned)s.p[s.pos + 3] << 8);
            s.pos += 4;
            if ((len ^ 0xFFFFu) != nlen) return false;
            if (s.pos + len > s.n) return false;
            out.insert(out.end(), s.p + s.pos, s.p + s.pos + len);
            s.pos += len;

        } else if (type == 1) {                // 固定 Huffman
            short lens[288];
            for (int i = 0; i < 144; ++i) lens[i] = 8;
            for (int i = 144; i < 256; ++i) lens[i] = 9;
            for (int i = 256; i < 280; ++i) lens[i] = 7;
            for (int i = 280; i < 288; ++i) lens[i] = 8;
            BuildHuff(&lencode, lens, 288);
            for (int i = 0; i < 30; ++i) lens[i] = 5;
            BuildHuff(&distcode, lens, 30);
            if (InflateCodes(s, &lencode, &distcode, out) != 0) return false;

        } else if (type == 2) {                // 动态 Huffman
            int hlit = Bits(s, 5); if (hlit < 0) return false; hlit += 257;
            int hdist = Bits(s, 5); if (hdist < 0) return false; hdist += 1;
            int hclen = Bits(s, 4); if (hclen < 0) return false; hclen += 4;
            if (hlit > 286 || hdist > 30) return false;

            static const int ORDER[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            short clen[19];
            for (int i = 0; i < 19; ++i) clen[i] = 0;
            for (int i = 0; i < hclen; ++i) {
                int b = Bits(s, 3);
                if (b < 0) return false;
                clen[ORDER[i]] = (short)b;
            }
            Huff clcode{};
            BuildHuff(&clcode, clen, 19);

            short lens[320];
            int idx = 0;
            while (idx < hlit + hdist) {
                int sym = DecodeSym(s, &clcode);
                if (sym < 0) return false;
                if (sym < 16) {
                    lens[idx++] = (short)sym;
                } else {
                    short val = 0;
                    int rep = 0;
                    if (sym == 16) {
                        if (idx == 0) return false;
                        val = lens[idx - 1];
                        int b = Bits(s, 2); if (b < 0) return false;
                        rep = 3 + b;
                    } else if (sym == 17) {
                        int b = Bits(s, 3); if (b < 0) return false;
                        rep = 3 + b;
                    } else {
                        int b = Bits(s, 7); if (b < 0) return false;
                        rep = 11 + b;
                    }
                    if (idx + rep > hlit + hdist) return false;
                    while (rep--) lens[idx++] = val;
                }
            }
            if (lens[256] == 0) return false;
            BuildHuff(&lencode, lens, hlit);
            BuildHuff(&distcode, lens + hlit, hdist);
            if (InflateCodes(s, &lencode, &distcode, out) != 0) return false;

        } else {
            return false;
        }
        if (last) break;
    }
    return true;
}

// ---------------------------------------------------------------- zip 结构
struct Entry {
    std::string name;
    std::vector<unsigned char> nameRaw, extraRaw;
    unsigned short flags = 0, method = 0, time = 0, date = 0;
    uint32_t crc = 0, csize = 0, usize = 0;
    uint32_t localOff = 0;
    size_t cdPos = 0;      // 中央目录记录在文件里的位置
    size_t localHdrEnd = 0;// 本地头部结束（压缩数据起点）
    std::vector<unsigned char> payload;  // 压缩数据（原样）
    bool patched = false;
    std::vector<unsigned char> rawOut;   // 改写后的明文（JSON）
    uint32_t outCrc = 0, outSize = 0;
};

uint16_t Rd16(const std::vector<unsigned char>& b, size_t o) {
    return (uint16_t)(b[o] | (b[o + 1] << 8));
}
uint32_t Rd32(const std::vector<unsigned char>& b, size_t o) {
    return (uint32_t)b[o] | ((uint32_t)b[o + 1] << 8) | ((uint32_t)b[o + 2] << 16) | ((uint32_t)b[o + 3] << 24);
}
// 在明文里替换所有 from -> to
size_t ReplaceAll(std::vector<unsigned char>& text, const std::string& from, const std::string& to) {
    if (from.empty()) return 0;
    size_t hits = 0;
    std::vector<unsigned char> out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        if (i + from.size() <= text.size() &&
            memcmp(text.data() + i, from.data(), from.size()) == 0) {
            out.insert(out.end(), (const unsigned char*)to.data(),
                       (const unsigned char*)to.data() + to.size());
            i += from.size();
            ++hits;
        } else {
            out.push_back(text[i++]);
        }
    }
    text.swap(out);
    return hits;
}

} // namespace

bool PatchInstallerJar(const std::string& srcJar, const std::string& dstJar,
                       const UrlRewrites& rewrites, std::wstring& err) {
    err.clear();
    std::vector<unsigned char> file;
    if (!ReadAll(srcJar, file)) { err = L"读不到安装器 jar"; return false; }

    // 找 EOCD
    size_t eocd = 0;
    bool found = false;
    size_t start = file.size() > 65557 ? file.size() - 65557 : 0;
    for (size_t i = file.size() >= 22 ? file.size() - 22 : 0; ; --i) {
        if (Rd32(file, i) == 0x06054b50u) { eocd = i; found = true; break; }
        if (i == start) break;
    }
    if (!found) { err = L"安装器 jar 结构不认识（找不到 zip 目录）"; return false; }

    uint16_t count = Rd16(file, eocd + 10);
    uint32_t cdOff = Rd32(file, eocd + 16);

    std::vector<Entry> ents;
    size_t p = cdOff;
    for (uint16_t i = 0; i < count; ++i) {
        if (p + 46 > file.size() || Rd32(file, p) != 0x02014b50u) {
            err = L"安装器 jar 的目录项坏了"; return false;
        }
        Entry e;
        e.cdPos = p;
        e.flags = Rd16(file, p + 8);
        e.method = Rd16(file, p + 10);
        e.time = Rd16(file, p + 12);
        e.date = Rd16(file, p + 14);
        e.crc = Rd32(file, p + 16);
        e.csize = Rd32(file, p + 20);
        e.usize = Rd32(file, p + 24);
        uint16_t nl = Rd16(file, p + 28), el = Rd16(file, p + 30), cl = Rd16(file, p + 32);
        e.localOff = Rd32(file, p + 42);
        e.nameRaw.assign(file.begin() + p + 46, file.begin() + p + 46 + nl);
        e.name = std::string((const char*)e.nameRaw.data(), nl);
        e.extraRaw.clear();
        if (el) e.extraRaw.assign(file.begin() + p + 46 + nl, file.begin() + p + 46 + nl + el);

        // 本地头部 → 压缩数据
        size_t lp = e.localOff;
        if (lp + 30 > file.size() || Rd32(file, lp) != 0x04034b50u) {
            err = L"安装器 jar 的本地头部坏了"; return false;
        }
        uint16_t lnl = Rd16(file, lp + 26), lel = Rd16(file, lp + 28);
        e.localHdrEnd = lp + 30 + lnl + lel;
        if (e.localHdrEnd + e.csize > file.size()) { err = L"安装器 jar 被截断了"; return false; }
        e.payload.assign(file.begin() + e.localHdrEnd,
                         file.begin() + e.localHdrEnd + e.csize);

        if (e.name == "install_profile.json" || e.name == "version.json") {
            std::vector<unsigned char> plain;
            if (e.method == 0) {
                plain = e.payload;
            } else if (e.method == 8) {
                if (!InflateRaw(e.payload, plain)) { err = L"解不开安装器里的 JSON（压缩数据坏了）"; return false; }
            } else {
                err = L"安装器里的 JSON 用了不认识的压缩方式";
                return false;
            }
            for (const auto& rw : rewrites) ReplaceAll(plain, rw.first, rw.second);
            e.patched = true;
            e.rawOut.swap(plain);
            e.outSize = (uint32_t)e.rawOut.size();
            e.outCrc = Crc32(e.rawOut.empty() ? nullptr : e.rawOut.data(), e.rawOut.size());
        }
        ents.push_back(e);
        p += 46 + nl + el + cl;
    }

    // 重新拼 jar
    std::vector<unsigned char> out;
    out.reserve(file.size() + 1024);
    std::vector<uint32_t> newOff(ents.size(), 0);

    auto put16 = [&](uint16_t v) { out.push_back((unsigned char)(v & 0xFF)); out.push_back((unsigned char)(v >> 8)); };
    auto put32 = [&](uint32_t v) { for (int k = 0; k < 4; ++k) out.push_back((unsigned char)((v >> (8 * k)) & 0xFF)); };

    for (size_t i = 0; i < ents.size(); ++i) {
        Entry& e = ents[i];
        newOff[i] = (uint32_t)out.size();
        put32(0x04034b50u);
        put16(20);                        // version needed
        put16(e.patched ? (unsigned short)(e.flags & ~0x0008) : e.flags);
        put16(e.patched ? (unsigned short)0 : e.method);
        put16(e.time);
        put16(e.date);
        put32(e.patched ? e.outCrc : e.crc);
        put32(e.patched ? e.outSize : e.csize);
        put32(e.patched ? e.outSize : e.usize);
        uint16_t llnl = Rd16(file, e.localOff + 26), llel = Rd16(file, e.localOff + 28);
        put16(llnl);
        put16(llel);
        out.insert(out.end(), file.begin() + e.localOff + 30, file.begin() + e.localOff + 30 + llnl);
        out.insert(out.end(), file.begin() + e.localOff + 30 + llnl,
                   file.begin() + e.localOff + 30 + llnl + llel);
        if (e.patched) {
            out.insert(out.end(), e.rawOut.begin(), e.rawOut.end());
        } else {
            out.insert(out.end(), e.payload.begin(), e.payload.end());
            if (e.flags & 0x0008) {       // 有数据描述符，原样带上
                size_t ds = (e.usize >= 0xFFFFFFFFu || e.csize >= 0xFFFFFFFFu) ? 24 : 16;
                if (e.localHdrEnd + e.csize + ds <= file.size())
                    out.insert(out.end(), file.begin() + e.localHdrEnd + e.csize,
                               file.begin() + e.localHdrEnd + e.csize + ds);
            }
        }
    }

    uint32_t cdStart = (uint32_t)out.size();
    for (size_t i = 0; i < ents.size(); ++i) {
        Entry& e = ents[i];
        size_t recLen = 46 + e.nameRaw.size() + e.extraRaw.size() + Rd16(file, e.cdPos + 32);
        std::vector<unsigned char> rec(file.begin() + e.cdPos, file.begin() + e.cdPos + recLen);
        // 改方法/CRC/大小/偏移
        uint16_t m = e.patched ? 0 : e.method;
        uint32_t crc = e.patched ? e.outCrc : e.crc;
        uint32_t cs = e.patched ? e.outSize : e.csize;
        uint32_t us = e.patched ? e.outSize : e.usize;
        for (int k = 0; k < 2; ++k) rec[10 + k] = (unsigned char)((m >> (8 * k)) & 0xFF);
        for (int k = 0; k < 4; ++k) rec[16 + k] = (unsigned char)((crc >> (8 * k)) & 0xFF);
        for (int k = 0; k < 4; ++k) rec[20 + k] = (unsigned char)((cs >> (8 * k)) & 0xFF);
        for (int k = 0; k < 4; ++k) rec[24 + k] = (unsigned char)((us >> (8 * k)) & 0xFF);
        for (int k = 0; k < 4; ++k) rec[42 + k] = (unsigned char)((newOff[i] >> (8 * k)) & 0xFF);
        out.insert(out.end(), rec.begin(), rec.end());
    }
    uint32_t cdSize = (uint32_t)out.size() - cdStart;

    put32(0x06054b50u);
    put16(0); put16(0);
    put16(count); put16(count);
    put32(cdSize);
    put32(cdStart);
    put16(0);

    if (!WriteAll(dstJar, out)) { err = L"写不出打过补丁的安装器"; return false; }
    return true;
}

bool ReadJarEntry(const std::string& jarPath, const std::string& entryName,
                  std::string& outUtf8, std::wstring& err) {
    err.clear();
    outUtf8.clear();
    std::vector<unsigned char> file;
    if (!ReadAll(jarPath, file)) { err = L"读不到安装器 jar"; return false; }

    size_t eocd = 0;
    bool found = false;
    size_t start = file.size() > 65557 ? file.size() - 65557 : 0;
    for (size_t i = file.size() >= 22 ? file.size() - 22 : 0; ; --i) {
        if (Rd32(file, i) == 0x06054b50u) { eocd = i; found = true; break; }
        if (i == start) break;
    }
    if (!found) { err = L"安装器 jar 结构不认识（找不到 zip 目录）"; return false; }

    uint16_t count = Rd16(file, eocd + 10);
    size_t p = Rd32(file, eocd + 16);
    for (uint16_t i = 0; i < count; ++i) {
        if (p + 46 > file.size() || Rd32(file, p) != 0x02014b50u) { err = L"安装器 jar 的目录项坏了"; return false; }
        uint16_t nl = Rd16(file, p + 28), el = Rd16(file, p + 30), cl = Rd16(file, p + 32);
        std::string name((const char*)file.data() + p + 46, nl);
        if (name == entryName) {
            uint16_t method = Rd16(file, p + 10);
            uint32_t csize = Rd32(file, p + 20), usize = Rd32(file, p + 24);
            size_t lp = Rd32(file, p + 42);
            uint16_t lnl = Rd16(file, lp + 26), lel = Rd16(file, lp + 28);
            size_t dataAt = lp + 30 + lnl + lel;
            if (dataAt + csize > file.size()) { err = L"安装器 jar 被截断了"; return false; }
            std::vector<unsigned char> payload(file.begin() + dataAt, file.begin() + dataAt + csize);
            std::vector<unsigned char> plain;
            if (method == 0) plain = payload;
            else if (method == 8) {
                if (!InflateRaw(payload, plain)) { err = L"解不开安装器里的 JSON（压缩数据坏了）"; return false; }
            } else { err = L"安装器里的 JSON 用了不认识的压缩方式"; return false; }
            (void)usize;
            outUtf8.assign((const char*)plain.data(), plain.size());
            return true;
        }
        p += 46 + nl + el + cl;
    }
    err = L"安装器里没有 " + std::wstring(entryName.begin(), entryName.end()) + L" 这个文件";
    return false;
}

uint32_t ZipCrc32(const unsigned char* p, size_t n) { return Crc32(p, n); }

bool ZipInflate(const std::vector<unsigned char>& in, std::vector<unsigned char>& out) {
    return InflateRaw(in, out);
}

} // namespace rb
