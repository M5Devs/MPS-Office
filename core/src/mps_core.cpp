// SPDX-License-Identifier: GPL-3.0-or-later
#include "mps_core.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <iterator>
#include <system_error>

namespace mps::core {
namespace {

constexpr std::size_t kSniffBytes = 16 * 1024;

std::string to_lower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string_view trim_dot(std::string_view extension) {
    while (!extension.empty() && extension.front() == '.') {
        extension.remove_prefix(1);
    }
    return extension;
}

bool contains(std::string_view haystack, std::string_view needle) noexcept {
    return haystack.find(needle) != std::string_view::npos;
}

constexpr std::array<std::uint8_t, 8> kOle2Magic{0xD0, 0xCF, 0x11, 0xE0,
                                                 0xA1, 0xB1, 0x1A, 0xE1};

bool starts_with(std::string_view data, std::string_view prefix) noexcept {
    return data.size() >= prefix.size() && data.compare(0, prefix.size(), prefix) == 0;
}

/// Resolves a ZIP container (OOXML/ODF) to a document family by inspecting the
/// payload entry names and the ODF `mimetype` entry.
DocumentKind classify_zip(std::string_view head) noexcept {
    if (contains(head, "application/vnd.oasis.opendocument.text") ||
        contains(head, "application/vnd.oasis.opendocument.text-template")) {
        return DocumentKind::Text;
    }
    if (contains(head, "application/vnd.oasis.opendocument.spreadsheet")) {
        return DocumentKind::Spreadsheet;
    }
    if (contains(head, "application/vnd.oasis.opendocument.presentation")) {
        return DocumentKind::Presentation;
    }
    if (contains(head, "application/vnd.oasis.opendocument.graphics")) {
        return DocumentKind::Drawing;
    }
    if (contains(head, "word/")) {
        return DocumentKind::Text;
    }
    if (contains(head, "xl/")) {
        return DocumentKind::Spreadsheet;
    }
    if (contains(head, "ppt/")) {
        return DocumentKind::Presentation;
    }
    return DocumentKind::Archive;
}

}  // namespace

std::string_view version_string() noexcept {
    // Rebuilt from the constants so the version has a single source of truth.
    static const std::string value = [] {
        std::string v;
        v.reserve(16);
        v += std::to_string(kVersionMajor);
        v += '.';
        v += std::to_string(kVersionMinor);
        v += '.';
        v += std::to_string(kVersionPatch);
        return v;
    }();
    return value;
}

std::string_view to_string(DocumentKind kind) noexcept {
    switch (kind) {
        case DocumentKind::Text: return "text";
        case DocumentKind::Spreadsheet: return "spreadsheet";
        case DocumentKind::Presentation: return "presentation";
        case DocumentKind::Pdf: return "pdf";
        case DocumentKind::Drawing: return "drawing";
        case DocumentKind::Archive: return "archive";
        case DocumentKind::Unknown: break;
    }
    return "unknown";
}

const std::vector<FormatInfo>& formats() noexcept {
    static const std::vector<FormatInfo> table = {
        {"txt", DocumentKind::Text, "text/plain"},
        {"md", DocumentKind::Text, "text/markdown"},
        {"rtf", DocumentKind::Text, "application/rtf"},
        {"odt", DocumentKind::Text, "application/vnd.oasis.opendocument.text"},
        {"docx", DocumentKind::Text,
         "application/vnd.openxmlformats-officedocument.wordprocessingml.document"},
        {"doc", DocumentKind::Text, "application/msword"},
        {"csv", DocumentKind::Spreadsheet, "text/csv"},
        {"tsv", DocumentKind::Spreadsheet, "text/tab-separated-values"},
        {"ods", DocumentKind::Spreadsheet, "application/vnd.oasis.opendocument.spreadsheet"},
        {"xlsx", DocumentKind::Spreadsheet,
         "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"},
        {"xls", DocumentKind::Spreadsheet, "application/vnd.ms-excel"},
        {"odp", DocumentKind::Presentation, "application/vnd.oasis.opendocument.presentation"},
        {"pptx", DocumentKind::Presentation,
         "application/vnd.openxmlformats-officedocument.presentationml.presentation"},
        {"ppt", DocumentKind::Presentation, "application/vnd.ms-powerpoint"},
        {"pdf", DocumentKind::Pdf, "application/pdf"},
        {"svg", DocumentKind::Drawing, "image/svg+xml"},
        {"odg", DocumentKind::Drawing, "application/vnd.oasis.opendocument.graphics"},
        {"zip", DocumentKind::Archive, "application/zip"},
    };
    return table;
}

std::optional<FormatInfo> format_for_extension(std::string_view extension) noexcept {
    const std::string needle = to_lower(trim_dot(extension));
    if (needle.empty()) {
        return std::nullopt;
    }
    const auto& table = formats();
    const auto it = std::find_if(table.begin(), table.end(), [&](const FormatInfo& info) {
        return info.extension == needle;
    });
    if (it == table.end()) {
        return std::nullopt;
    }
    return *it;
}

DocumentKind kind_for_extension(std::string_view extension) noexcept {
    const auto info = format_for_extension(extension);
    return info ? info->kind : DocumentKind::Unknown;
}

SniffResult sniff(const std::filesystem::path& path) noexcept {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
        return {SniffStatus::NotAFile, DocumentKind::Unknown};
    }

    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return {SniffStatus::NotAFile, DocumentKind::Unknown};
    }

    std::string head(kSniffBytes, '\0');
    stream.read(head.data(), static_cast<std::streamsize>(head.size()));
    if (stream.bad()) {
        return {SniffStatus::IoError, DocumentKind::Unknown};
    }
    head.resize(static_cast<std::size_t>(stream.gcount()));

    if (starts_with(head, "%PDF-")) {
        return {SniffStatus::Ok, DocumentKind::Pdf};
    }
    if (starts_with(head, "PK\x03\x04")) {
        return {SniffStatus::Ok, classify_zip(head)};
    }
    if (head.size() >= kOle2Magic.size() &&
        std::equal(kOle2Magic.begin(), kOle2Magic.end(),
                   reinterpret_cast<const std::uint8_t*>(head.data()))) {
        // Legacy OLE2 compound file: doc/xls/ppt share the header, so the
        // extension is the only discriminator available at this layer.
        return {SniffStatus::Ok, DocumentKind::Unknown};
    }
    if (contains(head, "<svg") || contains(head, "<SVG")) {
        return {SniffStatus::Ok, DocumentKind::Drawing};
    }
    return {SniffStatus::Ok, DocumentKind::Unknown};
}

std::optional<DocumentMeta> probe(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec) {
        return std::nullopt;
    }

    DocumentMeta meta;
    meta.title = path.stem().string();
    meta.size_bytes = std::filesystem::file_size(path, ec);
    if (ec) {
        return std::nullopt;
    }

    const SniffResult sniffed = sniff(path);
    const auto by_name = format_for_extension(path.extension().string());
    if (sniffed.status != SniffStatus::Ok) {
        return std::nullopt;
    }

    meta.kind = sniffed.kind != DocumentKind::Unknown
                    ? sniffed.kind
                    : (by_name ? by_name->kind : DocumentKind::Unknown);
    if (by_name && by_name->kind == meta.kind) {
        meta.mime = std::string(by_name->mime);
    }
    return meta;
}

std::optional<Document> Document::open(const std::filesystem::path& path) {
    auto meta = probe(path);
    if (!meta) {
        return std::nullopt;
    }
    return Document(path, std::move(*meta));
}

Capabilities capabilities() noexcept {
    return Capabilities{/*text=*/true, /*spreadsheet=*/true, /*presentation=*/true,
                        /*pdf=*/true, /*drawing=*/true};
}

}  // namespace mps::core
