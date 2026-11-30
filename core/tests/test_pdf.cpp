// SPDX-License-Identifier: GPL-3.0-or-later
// Tests for the MuPDF-backed PDF layer, using a generated single-page PDF.
#include "mps_pdf.hpp"
#include "test_support.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

using mps::pdf::PdfDocument;
using mps::pdf::RenderedPage;

constexpr int kPageWidthPt = 200;
constexpr int kPageHeightPt = 100;
constexpr const char* kSampleText = "Hello MPS-Office";

std::string escape_pdf_string(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (const char c : text) {
        if (c == '(' || c == ')' || c == '\\') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

std::string pad_offset(std::size_t offset) {
    std::string digits = std::to_string(offset);
    if (digits.size() >= 10) {
        return digits;
    }
    return std::string(10 - digits.size(), '0') + digits;
}

/// Builds a minimal, spec-valid PDF 1.4 with one page of Helvetica text.
std::string make_pdf(const std::string& text) {
    const std::string content =
        "BT /F1 18 Tf 20 50 Td (" + escape_pdf_string(text) + ") Tj ET";

    std::vector<std::string> objects;
    objects.push_back("<< /Type /Catalog /Pages 2 0 R >>");
    objects.push_back("<< /Type /Pages /Kids [3 0 R] /Count 1 >>");
    objects.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " +
                      std::to_string(kPageWidthPt) + " " + std::to_string(kPageHeightPt) +
                      "] /Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>");
    objects.push_back("<< /Length " + std::to_string(content.size()) + " >>\nstream\n" +
                      content + "\nendstream");
    objects.push_back("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>");

    std::string pdf = "%PDF-1.4\n";
    std::vector<std::size_t> offsets;
    offsets.reserve(objects.size());
    for (std::size_t i = 0; i < objects.size(); ++i) {
        offsets.push_back(pdf.size());
        pdf += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }

    const std::size_t xref_offset = pdf.size();
    pdf += "xref\n0 " + std::to_string(objects.size() + 1) + "\n";
    pdf += "0000000000 65535 f \n";
    for (const std::size_t offset : offsets) {
        pdf += pad_offset(offset) + " 00000 n \n";
    }
    pdf += "trailer\n<< /Size " + std::to_string(objects.size() + 1) + " /Root 1 0 R >>\n";
    pdf += "startxref\n" + std::to_string(xref_offset) + "\n%%EOF\n";
    return pdf;
}

std::vector<std::uint8_t> as_bytes(const std::string& text) {
    return std::vector<std::uint8_t>(text.begin(), text.end());
}

const std::uint8_t* pixel_at(const RenderedPage& page, int x, int y) {
    const std::size_t index = static_cast<std::size_t>(y) * static_cast<std::size_t>(page.stride) +
                              static_cast<std::size_t>(x) * 4U;
    return page.rgba.data() + index;
}

bool has_dark_opaque_pixel(const RenderedPage& page) {
    for (int y = 0; y < page.height; ++y) {
        for (int x = 0; x < page.width; ++x) {
            const std::uint8_t* px = pixel_at(page, x, y);
            const unsigned sum = static_cast<unsigned>(px[0]) + static_cast<unsigned>(px[1]) +
                                 static_cast<unsigned>(px[2]);
            if (px[3] == 255U && sum < 200U) {
                return true;
            }
        }
    }
    return false;
}

int count_transparent_pixels(const RenderedPage& page) {
    int transparent = 0;
    for (int y = 0; y < page.height; ++y) {
        for (int x = 0; x < page.width; ++x) {
            if (pixel_at(page, x, y)[3] == 0U) {
                ++transparent;
            }
        }
    }
    return transparent;
}

void test_open_memory_and_metadata(const std::vector<std::uint8_t>& bytes) {
    auto document = PdfDocument::open_memory(bytes);
    CHECK(document.has_value());
    if (!document) {
        std::fprintf(stderr, "open_memory failed: %s\n",
                     std::string(mps::pdf::last_error()).c_str());
        return;
    }
    CHECK(document->is_open());
    CHECK(document->page_count() == 1);

    const auto size = document->page_size(0);
    CHECK(size.has_value());
    if (size) {
        CHECK(std::fabs(size->width - static_cast<float>(kPageWidthPt)) < 0.5F);
        CHECK(std::fabs(size->height - static_cast<float>(kPageHeightPt)) < 0.5F);
    }
}

void test_render(const std::vector<std::uint8_t>& bytes) {
    auto document = PdfDocument::open_memory(bytes);
    CHECK(document.has_value());
    if (!document) {
        return;
    }

    const auto page = document->render_page(0, 1.0F);
    CHECK(page.has_value());
    if (!page) {
        std::fprintf(stderr, "render_page failed: %s\n",
                     std::string(mps::pdf::last_error()).c_str());
        return;
    }

    CHECK(page->width == kPageWidthPt);
    CHECK(page->height == kPageHeightPt);
    CHECK(page->stride == page->width * 4);
    CHECK(page->rgba.size() ==
          static_cast<std::size_t>(page->stride) * static_cast<std::size_t>(page->height));

    // Pixels must actually be written: not an all-zero buffer, with glyphs
    // painted dark and opaque while the untouched background stays transparent.
    const bool any_nonzero = std::any_of(page->rgba.begin(), page->rgba.end(),
                                         [](std::uint8_t value) { return value != 0U; });
    CHECK(any_nonzero);
    CHECK(has_dark_opaque_pixel(*page));
    CHECK(count_transparent_pixels(*page) > 0);

    const auto scaled = document->render_page(0, 2.0F);
    CHECK(scaled.has_value());
    if (scaled) {
        CHECK(scaled->width == kPageWidthPt * 2);
        CHECK(scaled->height == kPageHeightPt * 2);
        CHECK(scaled->stride == scaled->width * 4);
        CHECK(scaled->rgba.size() ==
              static_cast<std::size_t>(scaled->stride) * static_cast<std::size_t>(scaled->height));
        CHECK(has_dark_opaque_pixel(*scaled));
    }
}

void test_text_and_search(const std::vector<std::uint8_t>& bytes) {
    auto document = PdfDocument::open_memory(bytes);
    CHECK(document.has_value());
    if (!document) {
        return;
    }

    const auto text = document->extract_text(0);
    CHECK(text.has_value());
    if (text) {
        CHECK(text->find(kSampleText) != std::string::npos);
        CHECK(!text->empty());
    }

    const auto hits = document->search("MPS-Office");
    CHECK(!hits.empty());
    if (!hits.empty()) {
        const auto& hit = hits.front();
        CHECK(hit.page_index == 0);
        CHECK(hit.x1 > hit.x0);
        CHECK(hit.y1 > hit.y0);
        CHECK(hit.x0 >= 0.0F);
        CHECK(hit.y0 >= 0.0F);
        CHECK(hit.x1 <= static_cast<float>(kPageWidthPt));
        CHECK(hit.y1 <= static_cast<float>(kPageHeightPt));
    }

    CHECK(document->search("MPS-Office").size() == hits.size());
    CHECK(document->search("text-that-is-not-present").empty());
    CHECK(document->search("").empty());
}

void test_error_paths(const std::vector<std::uint8_t>& bytes) {
    CHECK(!PdfDocument::open("/nonexistent/directory/missing.pdf").has_value());
    CHECK(!mps::pdf::last_error().empty());

    CHECK(!PdfDocument::open_memory(std::span<const std::uint8_t>{}).has_value());
    CHECK(!mps::pdf::last_error().empty());

    const std::string garbage = "this is definitely not a PDF file";
    CHECK(!PdfDocument::open_memory(as_bytes(garbage)).has_value());
    CHECK(!mps::pdf::last_error().empty());

    auto document = PdfDocument::open_memory(bytes);
    CHECK(document.has_value());
    if (!document) {
        return;
    }

    CHECK(!document->page_size(-1).has_value());
    CHECK(!document->page_size(1).has_value());
    CHECK(!document->render_page(1, 1.0F).has_value());
    CHECK(!document->render_page(-1, 1.0F).has_value());
    CHECK(!document->render_page(0, 0.0F).has_value());
    CHECK(!document->render_page(0, -2.0F).has_value());
    CHECK(!document->render_page(0, std::numeric_limits<float>::quiet_NaN()).has_value());
    CHECK(!document->extract_text(1).has_value());
    CHECK(!document->extract_text(-1).has_value());
}

void test_move_semantics(const std::vector<std::uint8_t>& bytes) {
    auto original = PdfDocument::open_memory(bytes);
    CHECK(original.has_value());
    if (!original) {
        return;
    }

    PdfDocument moved = std::move(*original);
    CHECK(moved.is_open());
    CHECK(moved.page_count() == 1);
    CHECK(original->page_count() == 0);
    CHECK(!original->is_open());

    auto assigned = PdfDocument::open_memory(bytes);
    CHECK(assigned.has_value());
    if (assigned) {
        *assigned = std::move(moved);
        CHECK(assigned->page_count() == 1);
        CHECK(assigned->render_page(0, 0.5F).has_value());
    }
}

void test_open_from_disk(const std::string& pdf) {
    const mps::test::TempDir dir("mps_pdf_tests");
    const auto path = dir.file("sample.pdf", pdf);

    auto document = PdfDocument::open(path);
    CHECK(document.has_value());
    if (!document) {
        std::fprintf(stderr, "open(path) failed: %s\n",
                     std::string(mps::pdf::last_error()).c_str());
        return;
    }
    CHECK(document->page_count() == 1);

    const auto text = document->extract_text(0);
    CHECK(text.has_value());
    if (text) {
        CHECK(text->find(kSampleText) != std::string::npos);
    }

    const auto page = document->render_page(0, 1.0F);
    CHECK(page.has_value());
    if (page) {
        CHECK(page->width == kPageWidthPt);
        CHECK(page->height == kPageHeightPt);
    }
}

/// Exercises open/render/extract/destroy repeatedly so leaks and handle
/// mismanagement surface under valgrind or ASan runs.
void test_lifetime_stress(const std::vector<std::uint8_t>& bytes) {
    for (int iteration = 0; iteration < 32; ++iteration) {
        auto document = PdfDocument::open_memory(bytes);
        CHECK(document.has_value());
        if (!document) {
            return;
        }
        CHECK(document->render_page(0, 0.5F).has_value());
        CHECK(document->extract_text(0).has_value());
        CHECK(!document->search("MPS-Office").empty());
    }
}

void test_backend_version() {
    const auto version = mps::pdf::backend_version();
    CHECK(!version.empty());
    CHECK(version.find('.') != std::string_view::npos);
}

void test_copy_rgba_rows() {
    // Mirrors the Android path: MuPDF rows are tight, Bitmap rows may be padded.
    constexpr std::size_t width_px = 3;
    constexpr std::size_t rows = 2;
    constexpr std::size_t row_bytes = width_px * 4U;

    std::vector<std::uint8_t> src(row_bytes * rows);
    for (std::size_t i = 0; i < src.size(); ++i) {
        src[i] = static_cast<std::uint8_t>(i + 1U);
    }

    constexpr std::size_t dst_stride = row_bytes + 5U;  // padded, like AndroidBitmap
    std::vector<std::uint8_t> dst(dst_stride * rows, 0xEEU);

    mps::pdf::copy_rgba_rows(src.data(), row_bytes, dst.data(), dst_stride, row_bytes, rows);

    CHECK(std::equal(src.begin(), src.begin() + static_cast<std::ptrdiff_t>(row_bytes),
                     dst.begin()));
    CHECK(std::equal(src.begin() + static_cast<std::ptrdiff_t>(row_bytes), src.end(),
                     dst.begin() + static_cast<std::ptrdiff_t>(dst_stride)));
    // Padding bytes stay untouched.
    for (std::size_t row = 0; row < rows; ++row) {
        for (std::size_t pad = row_bytes; pad < dst_stride; ++pad) {
            CHECK(dst[row * dst_stride + pad] == 0xEEU);
        }
    }

    // Identical strides copy the whole block in one go.
    std::vector<std::uint8_t> tight(row_bytes * rows, 0U);
    mps::pdf::copy_rgba_rows(src.data(), row_bytes, tight.data(), row_bytes, row_bytes, rows);
    CHECK(tight == src);

    // Degenerate input must not write anything.
    std::vector<std::uint8_t> untouched(8, 0x7FU);
    mps::pdf::copy_rgba_rows(nullptr, row_bytes, untouched.data(), 8U, row_bytes, 1U);
    mps::pdf::copy_rgba_rows(src.data(), row_bytes, nullptr, 8U, row_bytes, 1U);
    mps::pdf::copy_rgba_rows(src.data(), row_bytes, untouched.data(), 8U, 0U, 1U);
    for (const auto value : untouched) {
        CHECK(value == 0x7FU);
    }
}

}  // namespace

int main() {
    const std::string pdf = make_pdf(kSampleText);
    const std::vector<std::uint8_t> bytes = as_bytes(pdf);

    test_backend_version();
    test_copy_rgba_rows();
    test_open_memory_and_metadata(bytes);
    test_render(bytes);
    test_text_and_search(bytes);
    test_error_paths(bytes);
    test_move_semantics(bytes);
    test_open_from_disk(pdf);
    test_lifetime_stress(bytes);

    return mps::test::summary("mps_pdf");
}
