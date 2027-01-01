#include "windows.hpp"
#include <Geode/utils/string.hpp>
#include <Windows.h>
#include <set>

namespace studio {

std::vector<std::string> const& fonts() {
    static auto const all = [] {
        std::set<std::string> found;
        LOGFONTW like{};
        like.lfCharSet = DEFAULT_CHARSET;
        HDC const dc = GetDC(nullptr);
        EnumFontFamiliesExW(dc, &like, +[](LOGFONTW const* f, TEXTMETRICW const*, DWORD type, LPARAM out) {
            // those with an @ are for writing from top to bottom
            if (type == TRUETYPE_FONTTYPE && f->lfFaceName[0] != L'@' && f->lfCharSet != SYMBOL_CHARSET) reinterpret_cast<std::set<std::string>*>(out)->insert(geode::utils::string::wideToUtf8(f->lfFaceName));
            return 1;
        }, reinterpret_cast<LPARAM>(&found), 0);
        ReleaseDC(nullptr, dc);
        return std::vector<std::string>(found.begin(), found.end());
    }();
    return all;
}

std::optional<Shape> textShape(std::string const& text, std::string const& font, bool bold, bool italic, float height) {
    auto const wide = geode::utils::string::utf8ToWide(text), face = geode::utils::string::utf8ToWide(font);
    if (wide.empty() || wide.size() > 500 || face.size() >= LF_FACESIZE) return {};
    HDC const dc = CreateCompatibleDC(nullptr);
    HFONT const f = CreateFontW(-400, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, italic, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, face.c_str());
    HGDIOBJ const before = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    Shape out;
    if (BeginPath(dc) && TextOutW(dc, 0, 0, wide.c_str(), static_cast<int>(wide.size())) && EndPath(dc)) {
        int const n = GetPath(dc, nullptr, nullptr, 0);
        if (n > 0) {
            std::vector<POINT> p(n);
            std::vector<BYTE> t(n);
            GetPath(dc, p.data(), t.data(), n);
            auto at = [&](int i) { return Vec{static_cast<float>(p[i].x), static_cast<float>(p[i].y)}; };
            for (int i = 0; i < n; i++) switch (t[i] & ~PT_CLOSEFIGURE) {
                case PT_MOVETO: out.loops.push_back({at(i)}); break;
                case PT_LINETO: if (!out.loops.empty()) out.loops.back().push_back(at(i)); break;
                case PT_BEZIERTO: if (!out.loops.empty() && i + 2 < n) curve(out.loops.back(), at(i), at(i + 1), at(i + 2), .05f), i += 2; break;
            }
        }
    }
    SelectObject(dc, before);
    DeleteObject(f);
    DeleteDC(dc);
    for (auto& l : out.loops) { // the outline has a lot more points than anyone sees
        if (l.size() > 1 && l.front() == l.back()) l.pop_back();
        l = simpler(l, 1.2f, true);
    }
    std::erase_if(out.loops, [](Loop const& l) { return l.size() < 3; });
    if (out.loops.empty()) return {};
    auto const [lo, hi] = out.box();
    for (auto& l : out.loops) for (auto& p : l) p = (p - (lo + hi) * .5f) * (height / 400);
    return out;
}

std::optional<Image> pictureFromClipboard() {
    if (!IsClipboardFormatAvailable(CF_DIB) || !OpenClipboard(nullptr)) return {};
    std::optional<Image> out;
    if (HANDLE const h = GetClipboardData(CF_DIB)) if (auto const info = static_cast<BITMAPINFO const*>(GlobalLock(h))) {
        auto const& head = info->bmiHeader;
        size_t const size = GlobalSize(h);
        int const w = head.biWidth, height = std::abs(head.biHeight);
        if (size > sizeof(BITMAPINFOHEADER) && head.biSize >= sizeof(BITMAPINFOHEADER) && head.biSize < size && w > 0 && height > 0 && w <= 16384 && height <= 16384) {
            size_t colors = head.biBitCount <= 8 ? (head.biClrUsed ? head.biClrUsed : size_t{1} << head.biBitCount) : 0;
            if (head.biCompression == BI_BITFIELDS && head.biSize == sizeof(BITMAPINFOHEADER)) colors = 3;
            size_t const start = head.biSize + colors * 4, need = head.biCompression == BI_RGB || head.biCompression == BI_BITFIELDS ? ((static_cast<size_t>(w) * head.biBitCount + 31) / 32 * 4) * height : head.biSizeImage;
            if (colors <= 256 && start < size && need <= size - start) {
                // Windows makes it smaller and 32 bit in one go
                float const fit = std::min(1.f, static_cast<float>(kMostPixels) / std::max(w, height));
                int const tw = std::max(1, static_cast<int>(w * fit)), th = std::max(1, static_cast<int>(height * fit));
                BITMAPINFO to{};
                to.bmiHeader = {sizeof(BITMAPINFOHEADER), tw, -th, 1, 32, BI_RGB};
                void* bits = nullptr;
                HDC const dc = CreateCompatibleDC(nullptr);
                HBITMAP const map = CreateDIBSection(dc, &to, DIB_RGB_COLORS, &bits, nullptr, 0);
                if (map && bits) {
                    HGDIOBJ const before = SelectObject(dc, map);
                    SetStretchBltMode(dc, HALFTONE);
                    if (StretchDIBits(dc, 0, 0, tw, th, 0, 0, w, height, reinterpret_cast<char const*>(info) + start, info, DIB_RGB_COLORS, SRCCOPY) > 0) {
                        GdiFlush();
                        out.emplace(tw, th);
                        auto const px = static_cast<uint8_t const*>(bits);
                        for (size_t i = 0; i < out->px.size(); i++) out->px[i] = {px[i * 4 + 2], px[i * 4 + 1], px[i * 4], 255};
                    }
                    SelectObject(dc, before);
                }
                if (map) DeleteObject(map);
                DeleteDC(dc);
            }
        }
        GlobalUnlock(h);
    }
    CloseClipboard();
    return out;
}

} // namespace studio
