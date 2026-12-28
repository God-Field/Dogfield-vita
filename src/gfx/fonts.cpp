#include "fonts.hpp"
#include <algorithm>
#include <cmath>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include FT_ADVANCES_H
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include "net/read_file.hpp"
#include "platform/log.hpp"
#include "platform/paths.hpp"

namespace gf {

char32_t nextLetter(std::string_view text, size_t& at) {
    if (at >= text.size()) return 0;
    const auto first = static_cast<unsigned char>(text[at++]);
    const int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
    char32_t letter = more ? first & (0x3F >> more) : first;
    for (int i = 0; i < more && at < text.size() && (text[at] & 0xC0) == 0x80; ++i) letter = (letter << 6) | (static_cast<unsigned char>(text[at++]) & 0x3F);
    return letter ? letter : 0xFFFD;
}

bool isWide(char32_t c) {
    return (c >= 0x1100 && c <= 0x11FF) || (c >= 0x2E80 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE6F) || (c >= 0xFF01 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x20000 && c <= 0x3FFFF);
}

static constexpr int FAMILIES = 5, BOLDENED = FAMILIES * 2; // added to the number of a regular face
static const char* const FILES[FAMILIES] = {"sans", "jp", "kr", "sc", "tc"};

/** A font of Asian letters, of which only parts are read. A FILE would ask the card for a kilobyte at a time. */
struct FontFile {
    FT_StreamRec stream{};
    int file = -1;
    std::string path;
    std::string part;     // the last piece
    unsigned long at = 0; // where it is from

    bool open(const std::string& name) {
        path = name;
        file = ::open(path.c_str(), O_RDONLY);
        const off_t size = file < 0 ? 0 : lseek(file, 0, SEEK_END);
        if (size <= 0) return false;
        stream.size = static_cast<unsigned long>(size);
        stream.descriptor.pointer = this;
        stream.read = read;
        return true;
    }
    ~FontFile() { if (file >= 0) close(file); }

    static unsigned long read(FT_Stream stream, unsigned long offset, unsigned char* to, unsigned long count) {
        auto& self = *static_cast<FontFile*>(stream->descriptor.pointer);
        if (count == 0) return offset > stream->size; // a seek
        const auto load = [&](unsigned long from, unsigned char* target, unsigned long bytes) {
            unsigned long done = 0;
            if (lseek(self.file, static_cast<off_t>(from), SEEK_SET) < 0) return done;
            while (done < bytes) {
                const ssize_t now = ::read(self.file, target + done, bytes - done);
                if (now <= 0) break;
                done += static_cast<unsigned long>(now);
            }
            return done;
        };
        constexpr unsigned long PART = 32 * 1024;
        const auto loadAll = [&](unsigned long from, unsigned char* target, unsigned long bytes) {
            const unsigned long wanted = std::min(bytes, stream->size - std::min(from, stream->size)), done = load(from, target, wanted);
            if (done == wanted) return done;
            // The console closes files while it sleeps.
            if (self.file >= 0) close(self.file);
            self.file = ::open(self.path.c_str(), O_RDONLY);
            return load(from, target, wanted);
        };
        if (count >= PART) return loadAll(offset, to, count);
        if (offset < self.at || offset + count > self.at + self.part.size()) {
            self.part.resize(PART);
            self.at = offset;
            self.part.resize(loadAll(offset, reinterpret_cast<unsigned char*>(self.part.data()), PART));
        }
        const unsigned long there = std::min<unsigned long>(count, self.at + self.part.size() - offset);
        std::memcpy(to, self.part.data() + (offset - self.at), there);
        return there;
    }
};

struct Fonts::Impl {
    FT_Library library = nullptr;
    FT_Face faces[FAMILIES * 2]{}; // two weights of each family
    bool isMissing[FAMILIES * 2]{};
    std::string latin[2]; // always in the memory
    FontFile files[FAMILIES * 2];
    float sizes[FAMILIES * 2]{};
    int order[FAMILIES] = {0, 1, 3, 2, 4};

    struct Found { int face; uint32_t index; float advance; };
    std::unordered_map<uint32_t, Found> found[2]; // by letter
    std::unordered_map<std::string, Line> lines[2];

    struct Sheet { Texture* texture; int x = 0, y = 0, row = 0; };
    std::vector<Sheet> sheets;
    std::unordered_map<uint64_t, Glyph> glyphs;
    bool isFull = false;

    FT_Face face(int number) {
        if (!faces[number] && !isMissing[number]) {
            // They are read from the file as letters are needed: all of them take more memory than everything else.
            const std::string path = std::string(GODFIELD_ASSETS "fonts/") + FILES[number / 2] + (number % 2 ? "-bold" : "") + (number < 2 ? ".ttf" : ".otf");
            if (number < 2) {
                latin[number] = readFile(path);
                isMissing[number] = FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte*>(latin[number].data()), static_cast<FT_Long>(latin[number].size()), 0, &faces[number]) != 0;
            } else {
                FT_Open_Args arguments{};
                arguments.flags = FT_OPEN_STREAM;
                arguments.stream = &files[number].stream;
                isMissing[number] = !files[number].open(path) || FT_Open_Face(library, &arguments, 0, &faces[number]) != 0;
            }
            if (isMissing[number]) {
                faces[number] = nullptr;
                logLine("Cannot load the font %s", path.c_str());
            }
        }
        return faces[number];
    }

    const Found& find(char32_t letter, bool isBold) {
        auto [entry, isNew] = found[isBold].try_emplace(static_cast<uint32_t>(letter));
        if (!isNew) return entry->second;
        Found& result = entry->second;
        result = {isBold, 0, 0.6f};
        for (int family : order) {
            // The bold files only have the letters of the game's own texts. Names of players are made bold here.
            for (int number = family * 2 + isBold; number >= family * 2; --number) {
                FT_Face candidate = face(number);
                const uint32_t index = candidate ? FT_Get_Char_Index(candidate, letter) : 0;
                if (!index) continue;
                FT_Fixed advance = 0;
                FT_Get_Advance(candidate, index, FT_LOAD_NO_SCALE, &advance);
                result = {number + (isBold && number % 2 == 0 ? BOLDENED : 0), index, static_cast<float>(advance) / static_cast<float>(candidate->units_per_EM)};
                return result;
            }
        }
        return result;
    }

    void clearSheets() {
        for (auto& sheet : sheets) gpu::destroy(sheet.texture);
        sheets.clear();
        glyphs.clear();
        isFull = false;
    }
};

Fonts::Fonts() : impl_(std::make_unique<Impl>()) {}
Fonts::~Fonts() = default;

bool Fonts::init() {
    if (FT_Init_FreeType(&impl_->library)) return false;
    return impl_->face(0) && impl_->face(1);
}

void Fonts::shutdown() {
    impl_->clearSheets();
    for (auto& face : impl_->faces) if (face) FT_Done_Face(face), face = nullptr;
    if (impl_->library) FT_Done_FreeType(impl_->library);
    impl_->library = nullptr;
}

void Fonts::setLanguage(const std::string& language) {
    const int first = language == "ko" ? 2 : language == "zh-hans" ? 3 : language == "zh-hant" ? 4 : 1;
    int at = 1;
    impl_->order[at++] = first;
    for (int family : {1, 3, 2, 4}) if (family != first) impl_->order[at++] = family;
    for (int bold = 0; bold < 2; ++bold) {
        impl_->found[bold].clear();
        impl_->lines[bold].clear();
    }
}

const Fonts::Line& Fonts::layout(std::string_view text, bool isBold) {
    auto& lines = impl_->lines[isBold];
    const auto known = lines.find(std::string(text));
    if (known != lines.end()) return known->second;
    if (lines.size() > 3000) lines.clear();
    Line line;
    int lastFace = -1;
    uint32_t last = 0;
    for (size_t at = 0; at < text.size();) {
        const char32_t letter = nextLetter(text, at);
        if (letter < 0x20 || letter == 0x200B || letter == 0x200D || (letter >= 0xFE00 && letter <= 0xFE0F)) continue; // nothing to see
        const auto& found = impl_->find(letter == 0xA0 ? U' ' : letter, isBold);
        FT_Face face = impl_->faces[found.face % BOLDENED];
        if (last && lastFace == found.face && face && FT_HAS_KERNING(face)) {
            FT_Vector kerning{};
            FT_Get_Kerning(face, last, found.index, FT_KERNING_UNSCALED, &kerning);
            line.width += static_cast<float>(kerning.x) / static_cast<float>(face->units_per_EM);
        }
        line.letters.push_back({found.face, found.index, line.width});
        line.width += found.advance;
        last = found.index;
        lastFace = found.face;
    }
    return lines.emplace(std::string(text), std::move(line)).first->second;
}

const Fonts::Glyph& Fonts::glyph(int number, uint32_t index, float size, int subpixel) {
    static const Glyph nothing;
    const auto pixels = static_cast<uint64_t>(std::clamp(size, 1.0f, 400.0f) * 16.0f + 0.5f); // sixteenths
    const uint64_t key = pixels << 32 | static_cast<uint64_t>(index) << 8 | static_cast<uint64_t>(number) << 3 | static_cast<uint64_t>(subpixel);
    const auto [entry, isNew] = impl_->glyphs.try_emplace(key);
    Glyph& glyph = entry->second;
    if (!isNew) return glyph;
    const bool isBoldened = number >= BOLDENED;
    number %= BOLDENED;
    FT_Face face = impl_->face(number);
    if (!face) return nothing;
    const float exact = static_cast<float>(pixels) / 16.0f;
    if (impl_->sizes[number] != exact) {
        FT_Set_Char_Size(face, 0, static_cast<FT_F26Dot6>(pixels * 4), 72, 72);
        impl_->sizes[number] = exact;
    }
    if (FT_Load_Glyph(face, index, FT_LOAD_NO_BITMAP | FT_LOAD_TARGET_LIGHT)) return nothing;
    if (isBoldened) { // as much as between the two weights of Noto Sans, to all sides
        const auto across = static_cast<FT_Pos>(exact * 64 * 0.045f), down = static_cast<FT_Pos>(exact * 64 * 0.03f);
        FT_Outline_EmboldenXY(&face->glyph->outline, across, down);
        FT_Outline_Translate(&face->glyph->outline, -across / 2, -down / 2);
    }
    if (subpixel) FT_Outline_Translate(&face->glyph->outline, subpixel * 64 / SUBPIXELS, 0);
    if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL)) return nothing;
    const FT_Bitmap& bitmap = face->glyph->bitmap;
    const int width = static_cast<int>(bitmap.width), height = static_cast<int>(bitmap.rows);
    if (!width || !height || width + 2 > SHEET || height + 2 > SHEET) return glyph;
    auto& sheets = impl_->sheets;
    if (!sheets.empty()) {
        auto& sheet = sheets.back();
        if (sheet.x + width + 1 > SHEET) {
            sheet.x = 0;
            sheet.y += sheet.row + 1;
            sheet.row = 0;
        }
    }
    if (sheets.empty() || sheets.back().y + height + 1 > SHEET) {
        if (sheets.size() >= 4) impl_->isFull = true;
        if (sheets.size() >= 6) {
            impl_->glyphs.erase(entry);
            return nothing; // until the next frame
        }
        auto* texture = gpu::create(SHEET, SHEET, true);
        if (!texture) return glyph;
        sheets.push_back({texture});
    }
    auto& sheet = sheets.back();
    gpu::write(sheet.texture, sheet.x, sheet.y, width, height, bitmap.buffer, bitmap.pitch);
    glyph = {sheet.texture, sheet.x, sheet.y, width, height, face->glyph->bitmap_left, face->glyph->bitmap_top};
    sheet.x += width + 1;
    sheet.row = std::max(sheet.row, height);
    return glyph;
}

void Fonts::trim() {
    if (!impl_->isFull) return;
    gpu::finish();
    impl_->clearSheets();
}

} // namespace gf
