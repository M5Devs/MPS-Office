// SPDX-License-Identifier: GPL-3.0-or-later
// MPS-Office shared core engine.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mps::core {

inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 1;
inline constexpr int kVersionPatch = 0;

/// Semantic version, e.g. "0.1.0".
std::string_view version_string() noexcept;

/// Document families the suite understands.
enum class DocumentKind : std::uint8_t {
    Unknown,
    Text,
    Spreadsheet,
    Presentation,
    Pdf,
    Drawing,
    Archive,
};

std::string_view to_string(DocumentKind kind) noexcept;

/// A file extension mapped to the document family and MIME type it carries.
struct FormatInfo {
    std::string_view extension;  ///< Lower-case, without the leading dot.
    DocumentKind kind;
    std::string_view mime;
};

/// Every format the engine can classify. Extensions are unique.
const std::vector<FormatInfo>& formats() noexcept;

/// Looks up a format by extension. Accepts ".odt" or "odt", any case.
std::optional<FormatInfo> format_for_extension(std::string_view extension) noexcept;

/// Convenience wrapper around format_for_extension().
DocumentKind kind_for_extension(std::string_view extension) noexcept;

enum class SniffStatus : std::uint8_t {
    Ok,        ///< Header read; `kind` is the best guess (may be Unknown).
    NotAFile,  ///< Missing, not regular, or unreadable.
    IoError,   ///< Opened but the read failed.
};

struct SniffResult {
    SniffStatus status = SniffStatus::NotAFile;
    DocumentKind kind = DocumentKind::Unknown;
};

/// Detects the document family from the leading bytes of a file, without
/// trusting the file name. Container formats (OOXML/ODF) are resolved to the
/// family of their payload where the header exposes it.
SniffResult sniff(const std::filesystem::path& path) noexcept;

struct DocumentMeta {
    std::string title;         ///< File stem, used until a parser supplies a better one.
    std::uintmax_t size_bytes = 0;
    DocumentKind kind = DocumentKind::Unknown;
    std::string mime;          ///< Empty when the format is unrecognised.
};

/// Reads lightweight metadata for a file. Returns nullopt when the path is not
/// a readable regular file. Content sniffing wins over the extension; the
/// extension is the fallback for formats whose header is inconclusive.
std::optional<DocumentMeta> probe(const std::filesystem::path& path);

/// An opened document handle. Parsing of the payload is the job of the
/// per-format modules layered on top of this core.
class Document {
public:
    static std::optional<Document> open(const std::filesystem::path& path);

    const std::filesystem::path& path() const noexcept { return path_; }
    const DocumentMeta& meta() const noexcept { return meta_; }
    DocumentKind kind() const noexcept { return meta_.kind; }
    std::string_view mime() const noexcept { return meta_.mime; }

private:
    Document(std::filesystem::path path, DocumentMeta meta)
        : path_(std::move(path)), meta_(std::move(meta)) {}

    std::filesystem::path path_;
    DocumentMeta meta_;
};

/// Document families this build of the core is compiled to support.
struct Capabilities {
    bool text = false;
    bool spreadsheet = false;
    bool presentation = false;
    bool pdf = false;
    bool drawing = false;
};

Capabilities capabilities() noexcept;

}  // namespace mps::core
