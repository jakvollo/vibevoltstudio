#pragma once

// Zero-dependency ZIP archive reader (Stored method 0 + full RFC 1951 Deflate method 8)
// plus a unified folder-or-archive asset reader for VibeVolt external theme packs (.vvtheme / .zip / folder).

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace VibeVolt::Ui {

class ZipArchive {
public:
  struct Entry {
    std::string name;
    uint16_t method = 0;
    uint32_t compSize = 0;
    uint32_t uncompSize = 0;
    uint32_t localHeaderOffset = 0;
  };

  bool open(const std::filesystem::path& filePath) {
    close();
    std::ifstream ifs(filePath, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    const auto sz = ifs.tellg();
    if (sz < 22 || sz > 256 * 1024 * 1024) return false; // 256 MB safety cap
    raw_.resize(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    if (!ifs.read(reinterpret_cast<char*>(raw_.data()), sz)) {
      close();
      return false;
    }
    if (!parseCentralDirectory()) {
      close();
      return false;
    }
    return true;
  }

  void close() {
    raw_.clear();
    entries_.clear();
    entriesByLower_.clear();
  }

  bool isOpen() const noexcept { return !entries_.empty(); }

  std::vector<std::string> listFiles() const {
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const auto& e : entries_) out.push_back(e.name);
    return out;
  }

  bool exists(const std::string& relPath) const {
    return findEntry(relPath) != nullptr;
  }

  bool readFile(const std::string& relPath, std::vector<uint8_t>& out) const {
    out.clear();
    const Entry* e = findEntry(relPath);
    if (!e) return false;
    if (e->uncompSize > 64u * 1024u * 1024u) return false; // 64 MB per-file cap
    const size_t lhOff = e->localHeaderOffset;
    if (lhOff + 30 > raw_.size()) return false;
    if (readU32(lhOff) != 0x04034B50u) return false;
    const uint16_t nameLen = readU16(lhOff + 26);
    const uint16_t extraLen = readU16(lhOff + 28);
    const size_t dataOff = lhOff + 30 + nameLen + extraLen;
    if (dataOff + e->compSize > raw_.size()) return false;

    const uint8_t* src = raw_.data() + dataOff;
    if (e->method == 0) {
      if (e->compSize != e->uncompSize) return false;
      out.assign(src, src + e->compSize);
      return true;
    }
    if (e->method == 8) {
      return inflateRaw(src, e->compSize, out, e->uncompSize);
    }
    return false;
  }

  static std::string normalizePath(std::string s) {
    std::replace(s.begin(), s.end(), '\\', '/');
    while (s.size() >= 2 && s[0] == '.' && s[1] == '/') s.erase(0, 2);
    while (!s.empty() && s.front() == '/') s.erase(s.begin());
    std::string out;
    out.reserve(s.size());
    for (char c : s) out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return out;
  }

private:
  uint16_t readU16(size_t off) const noexcept {
    return static_cast<uint16_t>(raw_[off]) | (static_cast<uint16_t>(raw_[off + 1]) << 8);
  }
  uint32_t readU32(size_t off) const noexcept {
    return static_cast<uint32_t>(raw_[off]) |
           (static_cast<uint32_t>(raw_[off + 1]) << 8) |
           (static_cast<uint32_t>(raw_[off + 2]) << 16) |
           (static_cast<uint32_t>(raw_[off + 3]) << 24);
  }

  const Entry* findEntry(const std::string& relPath) const {
    const std::string norm = normalizePath(relPath);
    if (auto it = entriesByLower_.find(norm); it != entriesByLower_.end()) {
      return &entries_[it->second];
    }
    // Also support archives that wrap everything in a single top-level root folder (e.g. mytheme/skin.json)
    if (!rootPrefix_.empty()) {
      if (auto it = entriesByLower_.find(rootPrefix_ + norm); it != entriesByLower_.end()) {
        return &entries_[it->second];
      }
    }
    return nullptr;
  }

  bool parseCentralDirectory() {
    const size_t minOff = (raw_.size() > 65557) ? (raw_.size() - 65557) : 0;
    size_t eocd = std::string::npos;
    for (size_t i = raw_.size() - 22; ; --i) {
      if (readU32(i) == 0x06054B50u) {
        const uint16_t commentLen = readU16(i + 20);
        if (i + 22 + commentLen == raw_.size()) {
          eocd = i;
          break;
        }
      }
      if (i == minOff) break;
    }
    if (eocd == std::string::npos) return false;

    const uint16_t totalEntries = readU16(eocd + 10);
    const uint32_t cdSize = readU32(eocd + 12);
    const uint32_t cdOff = readU32(eocd + 16);
    if (static_cast<size_t>(cdOff) + cdSize > raw_.size()) return false;

    size_t pos = cdOff;
    for (uint16_t i = 0; i < totalEntries; ++i) {
      if (pos + 46 > raw_.size() || readU32(pos) != 0x02014B50u) return false;
      const uint16_t method = readU16(pos + 10);
      const uint32_t compSize = readU32(pos + 20);
      const uint32_t uncompSize = readU32(pos + 24);
      const uint16_t nameLen = readU16(pos + 28);
      const uint16_t extraLen = readU16(pos + 30);
      const uint16_t commentLen = readU16(pos + 32);
      const uint32_t localOff = readU32(pos + 42);
      if (pos + 46 + nameLen + extraLen + commentLen > raw_.size()) return false;

      std::string name(reinterpret_cast<const char*>(raw_.data() + pos + 46), nameLen);
      pos += 46 + nameLen + extraLen + commentLen;

      if (name.empty() || name.back() == '/') continue;
      // ZipSlip guard
      std::string norm = normalizePath(name);
      if (norm.find("..") != std::string::npos) continue;

      Entry e;
      e.name = std::move(name);
      e.method = method;
      e.compSize = compSize;
      e.uncompSize = uncompSize;
      e.localHeaderOffset = localOff;
      entriesByLower_[norm] = entries_.size();
      entries_.push_back(std::move(e));
    }

    // Detect single top-level wrapper folder (e.g. "my_skin/skin.json")
    rootPrefix_.clear();
    if (!entries_.empty() && entriesByLower_.find("skin.json") == entriesByLower_.end() &&
        entriesByLower_.find("theme.json") == entriesByLower_.end()) {
      std::string common;
      bool same = true;
      for (const auto& [k, _] : entriesByLower_) {
        const size_t sl = k.find('/');
        if (sl == std::string::npos) { same = false; break; }
        const std::string pfx = k.substr(0, sl + 1);
        if (common.empty()) common = pfx;
        else if (common != pfx) { same = false; break; }
      }
      if (same && !common.empty()) rootPrefix_ = common;
    }
    return !entries_.empty();
  }

  // Full RFC 1951 Deflate inflater (uncompressed, fixed Huffman, dynamic Huffman)
  struct BitReader {
    const uint8_t* data = nullptr;
    size_t size = 0;
    size_t bytePos = 0;
    uint32_t bitBuf = 0;
    int bitCnt = 0;

    bool fill(int need) noexcept {
      while (bitCnt < need) {
        if (bytePos >= size) return false;
        bitBuf |= static_cast<uint32_t>(data[bytePos++]) << bitCnt;
        bitCnt += 8;
      }
      return true;
    }
    uint32_t readBits(int n, bool& ok) noexcept {
      if (n == 0) return 0;
      if (!fill(n)) { ok = false; return 0; }
      const uint32_t v = bitBuf & ((1u << n) - 1u);
      bitBuf >>= n;
      bitCnt -= n;
      return v;
    }
    void alignByte() noexcept {
      const int drop = bitCnt & 7;
      bitBuf >>= drop;
      bitCnt -= drop;
    }
  };

  struct HuffTree {
    static constexpr int kMaxBits = 15;
    std::array<int, kMaxBits + 1> count{};
    std::array<int, 320> symbols{};

    bool build(const uint8_t* lengths, int numSyms) noexcept {
      count.fill(0);
      for (int i = 0; i < numSyms; ++i) {
        if (lengths[i] > kMaxBits) return false;
        ++count[lengths[i]];
      }
      if (count[0] == numSyms) return true;
      int left = 1;
      for (int len = 1; len <= kMaxBits; ++len) {
        left <<= 1;
        left -= count[len];
        if (left < 0) return false;
      }
      std::array<int, kMaxBits + 1> offs{};
      for (int len = 1; len < kMaxBits; ++len) offs[len + 1] = offs[len] + count[len];
      for (int i = 0; i < numSyms; ++i) {
        if (lengths[i] != 0) symbols[offs[lengths[i]]++] = i;
      }
      return true;
    }

    int decode(BitReader& br, bool& ok) const noexcept {
      int code = 0, first = 0, index = 0;
      for (int len = 1; len <= kMaxBits; ++len) {
        code |= static_cast<int>(br.readBits(1, ok));
        if (!ok) return -1;
        const int cnt = count[len];
        if (code - cnt < first) return symbols[index + (code - first)];
        index += cnt;
        first = (first + cnt) << 1;
        code <<= 1;
      }
      ok = false;
      return -1;
    }
  };

  static bool inflateRaw(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& out, uint32_t expectedSize) {
    out.clear();
    out.reserve(expectedSize);
    BitReader br{src, srcLen, 0, 0, 0};
    bool ok = true;

    static constexpr uint16_t kLenBase[29] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr uint8_t kLenExt[29] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static constexpr uint16_t kDistBase[30] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static constexpr uint8_t kDistExt[30] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    static constexpr uint8_t kClOrder[19] = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

    HuffTree litTree, distTree;
    bool bfinal = false;
    while (!bfinal && ok) {
      bfinal = br.readBits(1, ok) != 0;
      const uint32_t btype = br.readBits(2, ok);
      if (!ok) return false;

      if (btype == 0) {
        br.alignByte();
        if (br.bytePos + 4 > br.size) return false;
        const uint16_t len = static_cast<uint16_t>(br.data[br.bytePos]) |
                             (static_cast<uint16_t>(br.data[br.bytePos + 1]) << 8);
        const uint16_t nlen = static_cast<uint16_t>(br.data[br.bytePos + 2]) |
                              (static_cast<uint16_t>(br.data[br.bytePos + 3]) << 8);
        br.bytePos += 4;
        if ((len ^ 0xFFFFu) != nlen || br.bytePos + len > br.size) return false;
        if (out.size() + len > 64u * 1024u * 1024u) return false;
        out.insert(out.end(), br.data + br.bytePos, br.data + br.bytePos + len);
        br.bytePos += len;
        continue;
      }

      if (btype == 1) {
        uint8_t litLens[288], distLens[32];
        for (int i = 0; i <= 143; ++i) litLens[i] = 8;
        for (int i = 144; i <= 255; ++i) litLens[i] = 9;
        for (int i = 256; i <= 279; ++i) litLens[i] = 7;
        for (int i = 280; i <= 287; ++i) litLens[i] = 8;
        for (int i = 0; i < 32; ++i) distLens[i] = 5;
        if (!litTree.build(litLens, 288) || !distTree.build(distLens, 32)) return false;
      } else if (btype == 2) {
        const int hlit = static_cast<int>(br.readBits(5, ok)) + 257;
        const int hdist = static_cast<int>(br.readBits(5, ok)) + 1;
        const int hclen = static_cast<int>(br.readBits(4, ok)) + 4;
        if (!ok || hlit > 286 || hdist > 30) return false;
        uint8_t clLens[19]{};
        for (int i = 0; i < hclen; ++i) clLens[kClOrder[i]] = static_cast<uint8_t>(br.readBits(3, ok));
        if (!ok) return false;
        HuffTree clTree;
        if (!clTree.build(clLens, 19)) return false;

        std::array<uint8_t, 320> lens{};
        int i = 0;
        const int total = hlit + hdist;
        while (i < total && ok) {
          const int sym = clTree.decode(br, ok);
          if (!ok || sym < 0) return false;
          if (sym < 16) {
            lens[i++] = static_cast<uint8_t>(sym);
          } else if (sym == 16) {
            if (i == 0) return false;
            const int rep = static_cast<int>(br.readBits(2, ok)) + 3;
            const uint8_t prev = lens[i - 1];
            if (i + rep > total) return false;
            for (int r = 0; r < rep; ++r) lens[i++] = prev;
          } else if (sym == 17) {
            const int rep = static_cast<int>(br.readBits(3, ok)) + 3;
            if (i + rep > total) return false;
            for (int r = 0; r < rep; ++r) lens[i++] = 0;
          } else if (sym == 18) {
            const int rep = static_cast<int>(br.readBits(7, ok)) + 11;
            if (i + rep > total) return false;
            for (int r = 0; r < rep; ++r) lens[i++] = 0;
          } else {
            return false;
          }
        }
        if (!ok || !litTree.build(lens.data(), hlit) || !distTree.build(lens.data() + hlit, hdist)) return false;
      } else {
        return false;
      }

      for (;;) {
        const int sym = litTree.decode(br, ok);
        if (!ok || sym < 0) return false;
        if (sym < 256) {
          if (out.size() >= 64u * 1024u * 1024u) return false;
          out.push_back(static_cast<uint8_t>(sym));
        } else if (sym == 256) {
          break;
        } else {
          const int li = sym - 257;
          if (li < 0 || li >= 29) return false;
          const int length = kLenBase[li] + static_cast<int>(br.readBits(kLenExt[li], ok));
          const int di = distTree.decode(br, ok);
          if (!ok || di < 0 || di >= 30) return false;
          const int dist = kDistBase[di] + static_cast<int>(br.readBits(kDistExt[di], ok));
          if (!ok || dist <= 0 || static_cast<size_t>(dist) > out.size()) return false;
          if (out.size() + static_cast<size_t>(length) > 64u * 1024u * 1024u) return false;
          for (int k = 0; k < length; ++k) {
            out.push_back(out[out.size() - static_cast<size_t>(dist)]);
          }
        }
      }
    }
    return ok;
  }

  std::vector<uint8_t> raw_;
  std::vector<Entry> entries_;
  std::unordered_map<std::string, size_t> entriesByLower_;
  std::string rootPrefix_;
};

// Unified asset reader: transparently reads from either a folder on disk or a .vvtheme/.zip archive in memory.
class PackAssetSource {
public:
  bool openFolder(const std::filesystem::path& dir) {
    close();
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return false;
    folder_ = dir;
    isArchive_ = false;
    return true;
  }

  bool openArchive(const std::filesystem::path& zipFile) {
    close();
    if (!zip_.open(zipFile)) return false;
    archivePath_ = zipFile;
    isArchive_ = true;
    return true;
  }

  void close() {
    zip_.close();
    folder_.clear();
    archivePath_.clear();
    isArchive_ = false;
  }

  bool isOpen() const noexcept { return isArchive_ ? zip_.isOpen() : !folder_.empty(); }
  bool isArchive() const noexcept { return isArchive_; }

  bool exists(const std::string& relPath) const {
    if (relPath.empty()) return false;
    if (isArchive_) return zip_.exists(relPath);
    if (relPath.find("..") != std::string::npos) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(folder_ / relPath, ec);
  }

  bool readBytes(const std::string& relPath, std::vector<uint8_t>& out) const {
    out.clear();
    if (relPath.empty() || relPath.find("..") != std::string::npos) return false;
    if (isArchive_) return zip_.readFile(relPath, out);
    std::ifstream ifs(folder_ / relPath, std::ios::binary | std::ios::ate);
    if (!ifs) return false;
    const auto sz = ifs.tellg();
    if (sz < 0 || sz > 64 * 1024 * 1024) return false;
    out.resize(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    return !out.empty() ? static_cast<bool>(ifs.read(reinterpret_cast<char*>(out.data()), sz)) : true;
  }

  bool readText(const std::string& relPath, std::string& out) const {
    std::vector<uint8_t> bytes;
    if (!readBytes(relPath, bytes)) return false;
    out.assign(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return true;
  }

private:
  bool isArchive_ = false;
  std::filesystem::path folder_;
  std::filesystem::path archivePath_;
  ZipArchive zip_;
};

} // namespace VibeVolt::Ui
