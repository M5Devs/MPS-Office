// SPDX-License-Identifier: GPL-3.0-or-later
//
// MuPDF reports errors with setjmp/longjmp, so a longjmp must never jump over
// a live C++ object, and no local variable may be live across the fz_try
// boundary (its value is undefined after a longjmp, which GCC's -Wclobbered
// flags). Every fz_try scope below therefore holds only raw pointers and
// writes its results through caller-provided out-parameters. All std::string
// and std::vector work happens once the MuPDF state has been unwound.
#include "mps_pdf.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <utility>

#include <mupdf/fitz.h>

namespace mps::pdf {
namespace {

constexpr int kMaxHitsPerPage = 256;
constexpr int kRgbaComponents = 4;

thread_local std::string g_last_error;

void clear_error() { g_last_error.clear(); }

void set_error_text(std::string message) { g_last_error = std::move(message); }

void set_error_from(fz_context* ctx, std::string_view prefix) {
    g_last_error.assign(prefix);
    const char* detail = fz_caught_message(ctx);
    if (detail != nullptr && *detail != '\0') {
        g_last_error.append(": ");
        g_last_error.append(detail);
    }
}

struct ContextDeleter {
    void operator()(fz_context* ctx) const noexcept {
        if (ctx != nullptr) {
            fz_drop_context(ctx);
        }
    }
};

struct DocumentDeleter {
    fz_context* ctx = nullptr;
    void operator()(fz_document* doc) const noexcept {
        if (doc != nullptr) {
            fz_drop_document(ctx, doc);
        }
    }
};

struct StreamDeleter {
    fz_context* ctx = nullptr;
    void operator()(fz_stream* stream) const noexcept {
        if (stream != nullptr) {
            fz_drop_stream(ctx, stream);
        }
    }
};

/// Frees a block handed over by fz_buffer_extract(). The context is created
/// with a null allocator, so MuPDF's fz_malloc/fz_free are malloc/free.
struct MallocDeleter {
    void operator()(unsigned char* block) const noexcept { std::free(block); }
};

using ContextPtr = std::unique_ptr<fz_context, ContextDeleter>;
using DocumentPtr = std::unique_ptr<fz_document, DocumentDeleter>;
using StreamPtr = std::unique_ptr<fz_stream, StreamDeleter>;

// MuPDF prints warnings and errors to stderr by default. As a library we stay
// quiet and surface failures through last_error() instead.
void discard_message(void*, const char*) {}

bool register_handlers(fz_context* ctx) {
    fz_try(ctx) { fz_register_document_handlers(ctx); }
    fz_catch(ctx) {
        set_error_from(ctx, "MuPDF handler registration failed");
        return false;
    }
    return true;
}

ContextPtr make_context() {
    fz_context* ctx = fz_new_context(nullptr, nullptr, FZ_STORE_DEFAULT);
    if (ctx == nullptr) {
        set_error_text("MuPDF context allocation failed");
        return {};
    }
    fz_set_warning_callback(ctx, discard_message, nullptr);
    fz_set_error_callback(ctx, discard_message, nullptr);
    if (!register_handlers(ctx)) {
        fz_drop_context(ctx);
        return {};
    }
    return ContextPtr(ctx);
}

bool open_path(fz_context* ctx, const char* filename, fz_document** out_doc) {
    fz_try(ctx) { *out_doc = fz_open_document(ctx, filename); }
    fz_catch(ctx) {
        set_error_from(ctx, "cannot open PDF");
        return false;
    }
    return true;
}

struct StreamDoc {
    fz_stream* stream = nullptr;
    fz_document* doc = nullptr;
};

bool open_memory_document(fz_context* ctx, unsigned char* data, std::size_t length,
                          StreamDoc* out) {
    fz_try(ctx) {
        out->stream = fz_open_memory(ctx, data, length);
        out->doc = fz_open_document_with_stream(ctx, "application/pdf", out->stream);
    }
    fz_catch(ctx) {
        if (out->stream != nullptr) {
            fz_drop_stream(ctx, out->stream);
        }
        out->stream = nullptr;
        out->doc = nullptr;
        set_error_from(ctx, "cannot open in-memory PDF");
        return false;
    }
    return true;
}

bool count_pages(fz_context* ctx, fz_document* doc, int* out_pages) {
    fz_try(ctx) { *out_pages = fz_count_pages(ctx, doc); }
    fz_catch(ctx) {
        set_error_from(ctx, "cannot count pages");
        return false;
    }
    return true;
}

bool bound_page(fz_context* ctx, fz_document* doc, int index, fz_rect* out_bounds) {
    fz_page* page = nullptr;
    fz_var(page);
    fz_try(ctx) {
        page = fz_load_page(ctx, doc, index);
        *out_bounds = fz_bound_page(ctx, page);
    }
    fz_always(ctx) { fz_drop_page(ctx, page); }
    fz_catch(ctx) {
        set_error_from(ctx, "cannot read page bounds");
        return false;
    }
    return true;
}

/// Pixels copied out of MuPDF, still premultiplied and owned by the caller.
struct RawRender {
    int width = 0;
    int height = 0;
    int stride = 0;
    int components = 0;
    unsigned char* pixels = nullptr;
};

bool render_raw(fz_context* ctx, fz_document* doc, int index, float scale, RawRender* out) {
    fz_page* page = nullptr;
    fz_pixmap* pixmap = nullptr;
    fz_var(page);
    fz_var(pixmap);

    fz_try(ctx) {
        page = fz_load_page(ctx, doc, index);
        pixmap = fz_new_pixmap_from_page(ctx, page, fz_scale(scale, scale),
                                         fz_device_rgb(ctx), 1);
        out->width = fz_pixmap_width(ctx, pixmap);
        out->height = fz_pixmap_height(ctx, pixmap);
        out->stride = fz_pixmap_stride(ctx, pixmap);
        out->components = fz_pixmap_components(ctx, pixmap);
        if (out->components == kRgbaComponents && out->width > 0 && out->height > 0 &&
            out->stride >= out->width * kRgbaComponents) {
            const std::size_t bytes =
                static_cast<std::size_t>(out->stride) * static_cast<std::size_t>(out->height);
            out->pixels = static_cast<unsigned char*>(std::malloc(bytes));
            if (out->pixels != nullptr) {
                std::memcpy(out->pixels, fz_pixmap_samples(ctx, pixmap), bytes);
            }
        }
    }
    fz_always(ctx) {
        fz_drop_pixmap(ctx, pixmap);
        fz_drop_page(ctx, page);
    }
    fz_catch(ctx) {
        std::free(out->pixels);
        out->pixels = nullptr;
        set_error_from(ctx, "cannot render page");
        return false;
    }

    if (out->components != kRgbaComponents || out->width <= 0 || out->height <= 0) {
        std::free(out->pixels);
        out->pixels = nullptr;
        set_error_text("unexpected pixmap layout from MuPDF");
        return false;
    }
    if (out->pixels == nullptr) {
        set_error_text("out of memory while rendering page");
        return false;
    }
    return true;
}

bool extract_raw(fz_context* ctx, fz_document* doc, int index, unsigned char** out_data,
                 std::size_t* out_length) {
    fz_page* page = nullptr;
    fz_buffer* buffer = nullptr;
    fz_var(page);
    fz_var(buffer);
    fz_try(ctx) {
        page = fz_load_page(ctx, doc, index);
        buffer = fz_new_buffer_from_page(ctx, page, nullptr);
        *out_length = fz_buffer_extract(ctx, buffer, out_data);
    }
    fz_always(ctx) {
        fz_drop_buffer(ctx, buffer);
        fz_drop_page(ctx, page);
    }
    fz_catch(ctx) {
        std::free(*out_data);
        *out_data = nullptr;
        *out_length = 0;
        set_error_from(ctx, "cannot extract text");
        return false;
    }
    return true;
}

bool search_page(fz_context* ctx, fz_document* doc, int index, const char* needle,
                 fz_quad* quads, int* marks, int capacity, int* out_found) {
    fz_page* page = nullptr;
    fz_var(page);
    fz_try(ctx) {
        page = fz_load_page(ctx, doc, index);
        *out_found = fz_search_page(ctx, page, needle, marks, quads, capacity);
    }
    fz_always(ctx) { fz_drop_page(ctx, page); }
    fz_catch(ctx) {
        set_error_from(ctx, "search failed");
        return false;
    }
    return true;
}

SearchHit hit_from_quad(int page_index, const fz_quad& quad) {
    const float xs[4] = {quad.ul.x, quad.ur.x, quad.ll.x, quad.lr.x};
    const float ys[4] = {quad.ul.y, quad.ur.y, quad.ll.y, quad.lr.y};
    return SearchHit{page_index,
                     *std::min_element(xs, xs + 4),
                     *std::min_element(ys, ys + 4),
                     *std::max_element(xs, xs + 4),
                     *std::max_element(ys, ys + 4)};
}

/// Converts MuPDF's premultiplied RGBA in place to straight RGBA.
void un_premultiply(unsigned char* pixels, int width, int height, int stride) {
    for (int y = 0; y < height; ++y) {
        unsigned char* row =
            pixels + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
        for (int x = 0; x < width; ++x) {
            unsigned char* px = row + static_cast<std::size_t>(x) * kRgbaComponents;
            const unsigned alpha = px[3];
            if (alpha == 0U) {
                px[0] = 0;
                px[1] = 0;
                px[2] = 0;
            } else if (alpha != 255U) {
                px[0] = static_cast<unsigned char>(
                    (static_cast<unsigned>(px[0]) * 255U + alpha / 2U) / alpha);
                px[1] = static_cast<unsigned char>(
                    (static_cast<unsigned>(px[1]) * 255U + alpha / 2U) / alpha);
                px[2] = static_cast<unsigned char>(
                    (static_cast<unsigned>(px[2]) * 255U + alpha / 2U) / alpha);
            }
        }
    }
}

}  // namespace

struct PdfDocument::Impl {
    // Declaration order is destruction order: doc -> stream -> bytes -> ctx.
    ContextPtr ctx;
    std::vector<std::uint8_t> bytes;
    StreamPtr stream;
    DocumentPtr doc;
    int pages = 0;
};

PdfDocument::PdfDocument(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

PdfDocument::~PdfDocument() = default;
PdfDocument::PdfDocument(PdfDocument&&) noexcept = default;
PdfDocument& PdfDocument::operator=(PdfDocument&&) noexcept = default;

std::optional<PdfDocument> PdfDocument::open(const std::filesystem::path& path) {
    clear_error();
    auto ctx = make_context();
    if (!ctx) {
        return std::nullopt;
    }

    const std::string filename = path.string();
    fz_document* doc = nullptr;
    if (!open_path(ctx.get(), filename.c_str(), &doc)) {
        return std::nullopt;
    }

    int pages = 0;
    if (!count_pages(ctx.get(), doc, &pages)) {
        fz_drop_document(ctx.get(), doc);
        return std::nullopt;
    }

    auto impl = std::make_unique<Impl>();
    impl->ctx = std::move(ctx);
    impl->doc = DocumentPtr(doc, DocumentDeleter{impl->ctx.get()});
    impl->pages = pages;
    return PdfDocument(std::move(impl));
}

std::optional<PdfDocument> PdfDocument::open_memory(std::span<const std::uint8_t> bytes) {
    clear_error();
    if (bytes.empty()) {
        set_error_text("empty PDF buffer");
        return std::nullopt;
    }

    auto ctx = make_context();
    if (!ctx) {
        return std::nullopt;
    }

    auto impl = std::make_unique<Impl>();
    impl->ctx = std::move(ctx);
    impl->bytes.assign(bytes.begin(), bytes.end());

    StreamDoc opened;
    if (!open_memory_document(impl->ctx.get(), impl->bytes.data(), impl->bytes.size(),
                              &opened)) {
        return std::nullopt;
    }

    // fz_open_document_with_stream only borrows the stream, so we keep it alive
    // alongside the document for the whole lifetime of this object.
    impl->stream = StreamPtr(opened.stream, StreamDeleter{impl->ctx.get()});
    impl->doc = DocumentPtr(opened.doc, DocumentDeleter{impl->ctx.get()});

    int pages = 0;
    if (!count_pages(impl->ctx.get(), opened.doc, &pages)) {
        return std::nullopt;
    }
    impl->pages = pages;
    return PdfDocument(std::move(impl));
}

int PdfDocument::page_count() const noexcept { return impl_ ? impl_->pages : 0; }

bool PdfDocument::is_open() const noexcept { return impl_ && impl_->doc != nullptr; }

std::optional<PageSize> PdfDocument::page_size(int page_index) const {
    clear_error();
    if (!is_open()) {
        set_error_text("document is not open");
        return std::nullopt;
    }
    if (page_index < 0 || page_index >= impl_->pages) {
        set_error_text("page index out of range");
        return std::nullopt;
    }

    fz_rect bounds{};
    if (!bound_page(impl_->ctx.get(), impl_->doc.get(), page_index, &bounds)) {
        return std::nullopt;
    }
    return PageSize{bounds.x1 - bounds.x0, bounds.y1 - bounds.y0};
}

std::optional<RenderedPage> PdfDocument::render_page(int page_index, float scale) const {
    clear_error();
    if (!is_open()) {
        set_error_text("document is not open");
        return std::nullopt;
    }
    if (!std::isfinite(scale) || scale <= 0.0F) {
        set_error_text("scale must be positive and finite");
        return std::nullopt;
    }
    if (page_index < 0 || page_index >= impl_->pages) {
        set_error_text("page index out of range");
        return std::nullopt;
    }

    RawRender raw;
    if (!render_raw(impl_->ctx.get(), impl_->doc.get(), page_index, scale, &raw)) {
        return std::nullopt;
    }

    const std::unique_ptr<unsigned char, MallocDeleter> guard(raw.pixels);
    un_premultiply(raw.pixels, raw.width, raw.height, raw.stride);

    const std::size_t bytes =
        static_cast<std::size_t>(raw.stride) * static_cast<std::size_t>(raw.height);
    RenderedPage page;
    page.width = raw.width;
    page.height = raw.height;
    page.stride = raw.stride;
    page.rgba.assign(raw.pixels, raw.pixels + bytes);
    return page;
}

std::optional<std::string> PdfDocument::extract_text(int page_index) const {
    clear_error();
    if (!is_open()) {
        set_error_text("document is not open");
        return std::nullopt;
    }
    if (page_index < 0 || page_index >= impl_->pages) {
        set_error_text("page index out of range");
        return std::nullopt;
    }

    unsigned char* data = nullptr;
    std::size_t length = 0;
    if (!extract_raw(impl_->ctx.get(), impl_->doc.get(), page_index, &data, &length)) {
        return std::nullopt;
    }

    const std::unique_ptr<unsigned char, MallocDeleter> guard(data);
    if (data == nullptr || length == 0) {
        return std::string{};
    }
    return std::string(reinterpret_cast<const char*>(data), length);
}

std::vector<SearchHit> PdfDocument::search(std::string_view query) const {
    clear_error();
    std::vector<SearchHit> hits;
    if (!is_open() || query.empty()) {
        return hits;
    }

    const std::string needle(query);
    for (int index = 0; index < impl_->pages; ++index) {
        fz_quad quads[kMaxHitsPerPage] = {};
        int marks[kMaxHitsPerPage] = {};
        int found = 0;
        if (!search_page(impl_->ctx.get(), impl_->doc.get(), index, needle.c_str(), quads,
                         marks, kMaxHitsPerPage, &found)) {
            continue;
        }
        for (int hit = 0; hit < found; ++hit) {
            hits.push_back(hit_from_quad(index, quads[hit]));
        }
    }
    return hits;
}

std::string_view last_error() noexcept { return g_last_error; }

void copy_rgba_rows(const std::uint8_t* src, std::size_t src_stride, std::uint8_t* dst,
                    std::size_t dst_stride, std::size_t row_bytes, std::size_t rows) noexcept {
    if (src == nullptr || dst == nullptr || row_bytes == 0U) {
        return;
    }
    if (src_stride == dst_stride) {
        std::memcpy(dst, src, src_stride * rows);
        return;
    }
    for (std::size_t row = 0; row < rows; ++row) {
        std::memcpy(dst + (row * dst_stride), src + (row * src_stride), row_bytes);
    }
}

std::string_view backend_version() noexcept { return std::string_view(FZ_VERSION); }

}  // namespace mps::pdf
