// armcom.cc - reading and writing ARMCOM object files.
//
// See armcom.h for the byte layout, and for why every address in the file is
// shifted by the 20-byte header.
#include "shared/armcom.h"

#include <string>

#include "shared/error.h"

namespace arm64 {

namespace {

using common::CompileError;

// The first word of each footer record says what kind of record it is.
constexpr uint64_t kRel = 0x01;
constexpr uint64_t kEsr = 0x11;
constexpr uint64_t kEsd = 0x12;

// Appends one 8-byte little-endian word.
void putWord(std::vector<uint8_t>& out, uint64_t value) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<uint8_t>(value >> (8 * i)));
}

// Appends an ESR or ESD record: kind, file address, name length, then one
// word per character of the name.
void putSymbolRecord(std::vector<uint8_t>& out, uint64_t kind, const SymbolRef& ref) {
    putWord(out, kind);
    putWord(out, ref.offset + kArmcomHeaderSize);
    putWord(out, ref.name.size());
    for (unsigned char c : ref.name) putWord(out, c);
}

// Adds `delta` to the 8-byte word at `offset` in `code`.
void shiftWord(std::vector<uint8_t>& code, uint64_t offset, int64_t delta) {
    if (offset + 8 > code.size()) throw CompileError("armcom", "relocation points outside the code");

    uint64_t value = 0;
    for (int i = 0; i < 8; ++i) value |= static_cast<uint64_t>(code[offset + i]) << (8 * i);
    value += static_cast<uint64_t>(delta);
    for (int i = 0; i < 8; ++i) code[offset + i] = static_cast<uint8_t>(value >> (8 * i));
}

// A bounds-checked reader over the header or footer, one 8-byte word at a time.
class Reader {
public:
    // Reads bytes[pos, end).
    Reader(const std::vector<uint8_t>& bytes, uint64_t pos, uint64_t end)
        : bytes_(bytes), pos_(pos), end_(end) {}

    // True once every word has been read.
    bool done() const { return pos_ >= end_; }

    // The next little-endian word. Throws if the range ends mid-word.
    uint64_t word() {
        if (pos_ + 8 > end_) throw CompileError("armcom", "truncated footer record");

        uint64_t value = 0;
        for (int i = 0; i < 8; ++i) value |= static_cast<uint64_t>(bytes_[pos_ + i]) << (8 * i);
        pos_ += 8;
        return value;
    }

    // The address field of a record, converted back to a code offset.
    uint64_t codeOffset() {
        uint64_t address = word();
        if (address < kArmcomHeaderSize) throw CompileError("armcom", "footer address inside header");
        return address - kArmcomHeaderSize;
    }

    // The rest of an ESR or ESD record: address, length, characters.
    SymbolRef symbol() {
        SymbolRef ref;
        ref.offset = codeOffset();
        uint64_t length = word();
        for (uint64_t i = 0; i < length; ++i) ref.name += static_cast<char>(word());
        return ref;
    }

private:
    const std::vector<uint8_t>& bytes_;
    uint64_t pos_;
    uint64_t end_;
};

}  // namespace

// Builds the footer first (it changes relocated words in the code copy), then
// writes header, code, footer.
std::vector<uint8_t> toArmcom(const ObjectFile& object) {
    // Relocated words switch from code offsets to file offsets (see armcom.h).
    std::vector<uint8_t> code = object.code;
    std::vector<uint8_t> footer;
    for (uint64_t offset : object.relocations) {
        shiftWord(code, offset, kArmcomHeaderSize);
        putWord(footer, kRel);
        putWord(footer, offset + kArmcomHeaderSize);
    }
    for (const SymbolRef& ref : object.imports) putSymbolRecord(footer, kEsr, ref);
    for (const SymbolRef& ref : object.exports) putSymbolRecord(footer, kEsd, ref);

    uint64_t endCode = kArmcomHeaderSize + code.size();
    std::vector<uint8_t> out;
    out.reserve(endCode + footer.size());

    for (int i = 0; i < 4; ++i) out.push_back(static_cast<uint8_t>(kArmcomCookie >> (8 * i)));
    putWord(out, endCode + footer.size());
    putWord(out, endCode);
    out.insert(out.end(), code.begin(), code.end());
    out.insert(out.end(), footer.begin(), footer.end());
    return out;
}

// Checks only the 4-byte cookie; fromArmcom() validates the rest.
bool isArmcom(const std::vector<uint8_t>& bytes) {
    if (bytes.size() < kArmcomHeaderSize) return false;

    uint32_t cookie = 0;
    for (int i = 0; i < 4; ++i) cookie |= static_cast<uint32_t>(bytes[i]) << (8 * i);
    return cookie == kArmcomCookie;
}

// Validates the header, copies the code, then replays the footer records,
// shifting relocated words back from file offsets to code offsets.
ObjectFile fromArmcom(const std::vector<uint8_t>& bytes) {
    if (!isArmcom(bytes)) throw CompileError("armcom", "not an ARMCOM file (bad cookie)");

    Reader header(bytes, 4, kArmcomHeaderSize);
    uint64_t endModule = header.word();
    uint64_t endCode = header.word();
    if (endModule != bytes.size()) {
        throw CompileError("armcom", "endModule (" + std::to_string(endModule) + ") does not match file size (" +
                                         std::to_string(bytes.size()) + ")");
    }
    if (endCode < kArmcomHeaderSize || endCode > endModule) throw CompileError("armcom", "endCode out of range");

    ObjectFile object;
    object.code.assign(bytes.begin() + kArmcomHeaderSize, bytes.begin() + endCode);

    Reader footer(bytes, endCode, endModule);
    while (!footer.done()) {
        uint64_t kind = footer.word();
        if (kind == kRel) {
            uint64_t offset = footer.codeOffset();
            shiftWord(object.code, offset, -static_cast<int64_t>(kArmcomHeaderSize));
            object.relocations.push_back(offset);
        } else if (kind == kEsr) {
            object.imports.push_back(footer.symbol());
        } else if (kind == kEsd) {
            object.exports.push_back(footer.symbol());
        } else {
            throw CompileError("armcom", "unknown footer record type " + std::to_string(kind));
        }
    }
    return object;
}

}  // namespace arm64
