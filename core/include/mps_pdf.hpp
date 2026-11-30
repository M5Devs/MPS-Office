// SPDX-License-Identifier: GPL-3.0-or-later
// PDF rendering and text extraction, backed by MuPDF.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mps::pdf {

/// Page dimensions in PDF points (1/72 inch).
struct PageSize {
    float width = 0.0f;
    float height = 0.0f;
};

/// A rasterised page. `rgba` is tightly packed RGBA8888: `stride * height`
/// bytes, four components per pixel, in R, G, B, A order with straight
/// (non-premultiplied) alpha. Fully transparent pixels are zeroed.
struct RenderedPage {
    int width = 0;
    int height = 0;
    int stride = 0;  ///< Bytes per row (== width * 4).
    std::vector<std::uint8_t> rgba;
};

/// One text match, in page coordinates (points, origin at the page's
/// bottom-left, y growing upwards).
struct SearchHit {
    int page_index = 0;
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

/// An open PDF document. Move-only: it owns MuPDF handles whose lifetime is
/// bound to this object. All accessors are const and may be called
/// concurrently from multiple threads on the same document.
class PdfDocument {
public:
    /// Opens a PDF from disk. Returns nullopt on any failure; see last_error().
    static std::optional<PdfDocument> open(const std::filesystem::path& path);

    /// Opens a PDF held in memory. The bytes are copied, so the caller's
    /// buffer may be released as soon as this returns.
    static std::optional<PdfDocument> open_memory(std::span<const std::uint8_t> bytes);

    ~PdfDocument();

    PdfDocument(PdfDocument&&) noexcept;
    PdfDocument& operator=(PdfDocument&&) noexcept;
    PdfDocument(const PdfDocument&) = delete;
    PdfDocument& operator=(const PdfDocument&) = delete;

    /// Number of pages, or 0 when the document is not open.
    int page_count() const noexcept;

    /// True when the document holds a live MuPDF handle.
    bool is_open() const noexcept;

    /// Page size in points. nullopt when `page_index` is out of range.
    std::optional<PageSize> page_size(int page_index) const;

    /// Renders a page at `scale` (1.0 = 72 dpi). nullopt when the page index
    /// is out of range, the scale is not finite and positive, or rendering
    /// fails.
    std::optional<RenderedPage> render_page(int page_index, float scale) const;

    /// Extracts the page's text as UTF-8. nullopt when the page index is out
    /// of range or extraction fails; an empty page yields an empty string.
    std::optional<std::string> extract_text(int page_index) const;

    /// Finds every occurrence of `query` across all pages. An empty query
    /// matches nothing.
    std::vector<SearchHit> search(std::string_view query) const;

private:
    struct Impl;
    explicit PdfDocument(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

/// Description of the most recent failure on the calling thread.
std::string_view last_error() noexcept;

/// Copies a rasterised page into a destination buffer that may be padded:
/// `dst_stride` is allowed to exceed `src_stride`, which is what Android's
/// Bitmap pixel buffers look like. Both buffers hold `rows` rows of
/// `row_bytes` bytes.
void copy_rgba_rows(const std::uint8_t* src, std::size_t src_stride,
                    std::uint8_t* dst, std::size_t dst_stride,
                    std::size_t row_bytes, std::size_t rows) noexcept;

/// MuPDF version this build is linked against.
std::string_view backend_version() noexcept;

}  // namespace mps::pdf
