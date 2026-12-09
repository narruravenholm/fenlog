#include "qr_encoder.h"

#include <algorithm>
#include <climits>
#include <cstdlib>

namespace qr_encoder {
namespace {

constexpr int kMinVersion = 1;
constexpr int kMaxVersion = 10;
// Error correction level M, versions 1..10 (index 0 unused).
constexpr int kEccCodewordsPerBlock[kMaxVersion + 1] = {-1, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26};
constexpr int kNumEccBlocks[kMaxVersion + 1] = {-1, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5};
constexpr int kFormatBitsM = 0;  // ECC level M in the format field

int NumRawDataModules(int version)
{
    int result = (16 * version + 128) * version + 64;
    if (version >= 2) {
        const int num_align = version / 7 + 2;
        result -= (25 * num_align - 10) * num_align - 55;
        if (version >= 7) {
            result -= 36;
        }
    }
    return result;
}

int NumDataCodewords(int version)
{
    return NumRawDataModules(version) / 8 -
           kEccCodewordsPerBlock[version] * kNumEccBlocks[version];
}

bool GetBit(long value, int index)
{
    return ((value >> index) & 1) != 0;
}

uint8_t GfMultiply(uint8_t x, uint8_t y)
{
    int z = 0;
    for (int i = 7; i >= 0; --i) {
        z = (z << 1) ^ ((z >> 7) * 0x11D);
        z ^= ((y >> i) & 1) * x;
    }
    return static_cast<uint8_t>(z);
}

std::vector<uint8_t> RsDivisor(int degree)
{
    std::vector<uint8_t> result(static_cast<size_t>(degree), 0);
    result.back() = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (size_t j = 0; j < result.size(); ++j) {
            result[j] = GfMultiply(result[j], root);
            if (j + 1 < result.size()) {
                result[j] ^= result[j + 1];
            }
        }
        root = GfMultiply(root, 0x02);
    }
    return result;
}

std::vector<uint8_t> RsRemainder(const std::vector<uint8_t>& data,
                                 const std::vector<uint8_t>& divisor)
{
    std::vector<uint8_t> result(divisor.size(), 0);
    for (const uint8_t b : data) {
        const uint8_t factor = b ^ result.front();
        result.erase(result.begin());
        result.push_back(0);
        for (size_t i = 0; i < result.size(); ++i) {
            result[i] ^= GfMultiply(divisor[i], factor);
        }
    }
    return result;
}

class Builder {
public:
    explicit Builder(int version)
        : version_(version),
          size_(version * 4 + 17),
          modules_(static_cast<size_t>(size_ * size_), 0),
          is_function_(static_cast<size_t>(size_ * size_), 0)
    {
    }

    int size() const { return size_; }

    void DrawFunctionPatterns()
    {
        for (int i = 0; i < size_; ++i) {
            SetFunction(6, i, i % 2 == 0);
            SetFunction(i, 6, i % 2 == 0);
        }
        DrawFinder(3, 3);
        DrawFinder(size_ - 4, 3);
        DrawFinder(3, size_ - 4);

        const std::vector<int> align = AlignmentPositions();
        const int count = static_cast<int>(align.size());
        for (int i = 0; i < count; ++i) {
            for (int j = 0; j < count; ++j) {
                const bool corner = (i == 0 && j == 0) || (i == 0 && j == count - 1) ||
                                    (i == count - 1 && j == 0);
                if (!corner) {
                    DrawAlignment(align[static_cast<size_t>(i)], align[static_cast<size_t>(j)]);
                }
            }
        }
        DrawFormatBits(0);  // reserve; redrawn with the chosen mask
        DrawVersion();
    }

    void DrawCodewords(const std::vector<uint8_t>& data)
    {
        size_t i = 0;
        for (int right = size_ - 1; right >= 1; right -= 2) {
            if (right == 6) {
                right = 5;
            }
            for (int vert = 0; vert < size_; ++vert) {
                for (int j = 0; j < 2; ++j) {
                    const int x = right - j;
                    const bool upward = ((right + 1) & 2) == 0;
                    const int y = upward ? size_ - 1 - vert : vert;
                    if (!IsFunction(x, y) && i < data.size() * 8) {
                        Set(x, y, GetBit(data[i >> 3], 7 - static_cast<int>(i & 7)));
                        ++i;
                    }
                }
            }
        }
    }

    void ApplyMask(int mask)
    {
        for (int y = 0; y < size_; ++y) {
            for (int x = 0; x < size_; ++x) {
                bool invert = false;
                switch (mask) {
                    case 0: invert = (x + y) % 2 == 0; break;
                    case 1: invert = y % 2 == 0; break;
                    case 2: invert = x % 3 == 0; break;
                    case 3: invert = (x + y) % 3 == 0; break;
                    case 4: invert = (x / 3 + y / 2) % 2 == 0; break;
                    case 5: invert = x * y % 2 + x * y % 3 == 0; break;
                    case 6: invert = (x * y % 2 + x * y % 3) % 2 == 0; break;
                    default: invert = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
                }
                if (invert && !IsFunction(x, y)) {
                    Set(x, y, !Get(x, y));
                }
            }
        }
    }

    void DrawFormatBits(int mask)
    {
        const int data = (kFormatBitsM << 3) | mask;
        int rem = data;
        for (int i = 0; i < 10; ++i) {
            rem = (rem << 1) ^ ((rem >> 9) * 0x537);
        }
        const int bits = ((data << 10) | rem) ^ 0x5412;

        for (int i = 0; i <= 5; ++i) {
            SetFunction(8, i, GetBit(bits, i));
        }
        SetFunction(8, 7, GetBit(bits, 6));
        SetFunction(8, 8, GetBit(bits, 7));
        SetFunction(7, 8, GetBit(bits, 8));
        for (int i = 9; i < 15; ++i) {
            SetFunction(14 - i, 8, GetBit(bits, i));
        }
        for (int i = 0; i < 8; ++i) {
            SetFunction(size_ - 1 - i, 8, GetBit(bits, i));
        }
        for (int i = 8; i < 15; ++i) {
            SetFunction(8, size_ - 15 + i, GetBit(bits, i));
        }
        SetFunction(8, size_ - 8, true);  // always-dark module
    }

    // Penalty score per ISO 18004 section 7.8.3 (N1 runs, N2 blocks, N3 finder-like, N4 balance).
    long Penalty() const
    {
        long result = 0;
        for (int pass = 0; pass < 2; ++pass) {
            for (int a = 0; a < size_; ++a) {
                bool run_color = false;
                int run = 0;
                int history = 0;  // sliding 11-module window for N3
                for (int b = 0; b < size_; ++b) {
                    const bool dark = pass == 0 ? Get(b, a) : Get(a, b);
                    if (b > 0 && dark == run_color) {
                        ++run;
                        if (run == 5) {
                            result += 3;
                        } else if (run > 5) {
                            ++result;
                        }
                    } else {
                        run_color = dark;
                        run = 1;
                    }
                    history = ((history << 1) | (dark ? 1 : 0)) & 0x7FF;
                    if (b >= 10 && (history == 0x05D || history == 0x5D0)) {
                        result += 40;  // 1:1:3:1:1 with 4 light modules on one side
                    }
                }
            }
        }
        for (int y = 0; y < size_ - 1; ++y) {
            for (int x = 0; x < size_ - 1; ++x) {
                const bool c = Get(x, y);
                if (c == Get(x + 1, y) && c == Get(x, y + 1) && c == Get(x + 1, y + 1)) {
                    result += 3;
                }
            }
        }
        long dark = 0;
        for (const uint8_t m : modules_) {
            dark += m;
        }
        const long total = static_cast<long>(size_) * size_;
        const long k = (std::labs(dark * 20 - total * 10) + total - 1) / total - 1;
        result += std::max(0L, k) * 10;
        return result;
    }

    const std::vector<uint8_t>& modules() const { return modules_; }

private:
    bool Get(int x, int y) const { return modules_[Index(x, y)] != 0; }
    bool IsFunction(int x, int y) const { return is_function_[Index(x, y)] != 0; }
    size_t Index(int x, int y) const { return static_cast<size_t>(y) * size_ + x; }
    void Set(int x, int y, bool dark) { modules_[Index(x, y)] = dark ? 1 : 0; }
    void SetFunction(int x, int y, bool dark)
    {
        Set(x, y, dark);
        is_function_[Index(x, y)] = 1;
    }

    void DrawFinder(int cx, int cy)
    {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const int dist = std::max(std::abs(dx), std::abs(dy));
                const int x = cx + dx;
                const int y = cy + dy;
                if (x >= 0 && x < size_ && y >= 0 && y < size_) {
                    SetFunction(x, y, dist != 2 && dist != 4);
                }
            }
        }
    }

    void DrawAlignment(int cx, int cy)
    {
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                SetFunction(cx + dx, cy + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
            }
        }
    }

    void DrawVersion()
    {
        if (version_ < 7) {
            return;
        }
        int rem = version_;
        for (int i = 0; i < 12; ++i) {
            rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
        }
        const long bits = (static_cast<long>(version_) << 12) | rem;
        for (int i = 0; i < 18; ++i) {
            const bool bit = GetBit(bits, i);
            const int a = size_ - 11 + i % 3;
            const int b = i / 3;
            SetFunction(a, b, bit);
            SetFunction(b, a, bit);
        }
    }

    std::vector<int> AlignmentPositions() const
    {
        if (version_ == 1) {
            return {};
        }
        const int num_align = version_ / 7 + 2;
        const int step = (version_ * 4 + num_align * 2 + 1) / (num_align * 2 - 2) * 2;
        std::vector<int> result;
        for (int i = 0, pos = version_ * 4 + 10; i < num_align - 1; ++i, pos -= step) {
            result.insert(result.begin(), pos);
        }
        result.insert(result.begin(), 6);
        return result;
    }

    int version_;
    int size_;
    std::vector<uint8_t> modules_;
    std::vector<uint8_t> is_function_;
};

std::vector<uint8_t> AddEccAndInterleave(const std::vector<uint8_t>& data, int version)
{
    const int num_blocks = kNumEccBlocks[version];
    const int block_ecc_len = kEccCodewordsPerBlock[version];
    const int raw_codewords = NumRawDataModules(version) / 8;
    const int num_short_blocks = num_blocks - raw_codewords % num_blocks;
    const int short_block_len = raw_codewords / num_blocks;

    std::vector<std::vector<uint8_t>> blocks;
    const std::vector<uint8_t> divisor = RsDivisor(block_ecc_len);
    size_t k = 0;
    for (int i = 0; i < num_blocks; ++i) {
        const int dat_len = short_block_len - block_ecc_len + (i < num_short_blocks ? 0 : 1);
        std::vector<uint8_t> dat(data.begin() + static_cast<long>(k),
                                 data.begin() + static_cast<long>(k + dat_len));
        k += static_cast<size_t>(dat_len);
        const std::vector<uint8_t> ecc = RsRemainder(dat, divisor);
        if (i < num_short_blocks) {
            dat.push_back(0);
        }
        dat.insert(dat.end(), ecc.begin(), ecc.end());
        blocks.push_back(std::move(dat));
    }

    std::vector<uint8_t> result;
    for (size_t i = 0; i < blocks.front().size(); ++i) {
        for (size_t j = 0; j < blocks.size(); ++j) {
            if (i != static_cast<size_t>(short_block_len - block_ecc_len) ||
                j >= static_cast<size_t>(num_short_blocks)) {
                result.push_back(blocks[j][i]);
            }
        }
    }
    return result;
}

}  // namespace

QrMatrix Encode(const std::string& text)
{
    QrMatrix matrix = {};
    const int data_bits_needed = 4 + 8 + static_cast<int>(text.size()) * 8;  // byte mode, v1-9
    int version = kMinVersion;
    for (; version <= kMaxVersion; ++version) {
        // Character count is 8 bits for versions 1-9 and 16 bits from version 10.
        const int needed = data_bits_needed + (version >= 10 ? 8 : 0);
        if (needed <= NumDataCodewords(version) * 8) {
            break;
        }
    }
    if (version > kMaxVersion) {
        return matrix;
    }

    std::vector<bool> bits;
    const auto append = [&bits](uint32_t value, int count) {
        for (int i = count - 1; i >= 0; --i) {
            bits.push_back(((value >> i) & 1U) != 0);
        }
    };
    append(0x4, 4);
    append(static_cast<uint32_t>(text.size()), version >= 10 ? 16 : 8);
    for (const char c : text) {
        append(static_cast<uint8_t>(c), 8);
    }
    const size_t capacity_bits = static_cast<size_t>(NumDataCodewords(version)) * 8;
    append(0, static_cast<int>(std::min<size_t>(4, capacity_bits - bits.size())));
    append(0, static_cast<int>((8 - bits.size() % 8) % 8));
    for (uint8_t pad = 0xEC; bits.size() < capacity_bits; pad ^= 0xEC ^ 0x11) {
        append(pad, 8);
    }

    std::vector<uint8_t> data(bits.size() / 8, 0);
    for (size_t i = 0; i < bits.size(); ++i) {
        if (bits[i]) {
            data[i >> 3] |= static_cast<uint8_t>(1U << (7 - (i & 7)));
        }
    }

    Builder base(version);
    base.DrawFunctionPatterns();
    base.DrawCodewords(AddEccAndInterleave(data, version));

    long best_penalty = LONG_MAX;
    for (int mask = 0; mask < 8; ++mask) {
        Builder candidate = base;
        candidate.ApplyMask(mask);
        candidate.DrawFormatBits(mask);
        const long penalty = candidate.Penalty();
        if (penalty < best_penalty) {
            best_penalty = penalty;
            matrix.size = candidate.size();
            matrix.modules = candidate.modules();
        }
    }
    return matrix;
}

std::string WifiJoinPayload(const std::string& ssid, const std::string& password)
{
    const auto escape = [](const std::string& value) {
        std::string out;
        for (const char c : value) {
            if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') {
                out.push_back('\\');
            }
            out.push_back(c);
        }
        return out;
    };
    if (password.empty()) {
        return "WIFI:S:" + escape(ssid) + ";T:nopass;;";
    }
    return "WIFI:S:" + escape(ssid) + ";T:WPA;P:" + escape(password) + ";;";
}

}  // namespace qr_encoder
