// SPDX-License-Identifier: GPL-3.0-or-later
// Self-contained test runner for mps_core (no external test framework).
#include "mps_core.hpp"

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* expression, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
    }
}

#define CHECK(expr) check((expr), #expr, __FILE__, __LINE__)

using mps::core::DocumentKind;

class TempDir {
public:
    TempDir() {
        path_ = std::filesystem::temp_directory_path() / "mps_core_tests";
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    std::filesystem::path file(const std::string& name, const std::string& contents) const {
        const auto target = path_ / name;
        std::ofstream out(target, std::ios::binary);
        out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        return target;
    }

private:
    std::filesystem::path path_;
};

void test_version() {
    const auto version = mps::core::version_string();
    CHECK(!version.empty());
    CHECK(version == "0.1.0");
    CHECK(mps::core::kVersionMajor == 0);
}

void test_format_table() {
    const auto& table = mps::core::formats();
    CHECK(!table.empty());
    for (std::size_t i = 0; i < table.size(); ++i) {
        CHECK(!table[i].extension.empty());
        CHECK(!table[i].mime.empty());
        CHECK(table[i].extension.front() != '.');
        for (std::size_t j = i + 1; j < table.size(); ++j) {
            CHECK(table[i].extension != table[j].extension);
        }
    }
}

void test_extension_classification() {
    using mps::core::kind_for_extension;
    CHECK(kind_for_extension("odt") == DocumentKind::Text);
    CHECK(kind_for_extension(".docx") == DocumentKind::Text);
    CHECK(kind_for_extension("DOCX") == DocumentKind::Text);
    CHECK(kind_for_extension("xlsx") == DocumentKind::Spreadsheet);
    CHECK(kind_for_extension(".pptx") == DocumentKind::Presentation);
    CHECK(kind_for_extension("pdf") == DocumentKind::Pdf);
    CHECK(kind_for_extension("svg") == DocumentKind::Drawing);
    CHECK(kind_for_extension("exe") == DocumentKind::Unknown);
    CHECK(kind_for_extension("") == DocumentKind::Unknown);

    const auto pdf = mps::core::format_for_extension(".PDF");
    CHECK(pdf.has_value());
    CHECK(pdf && pdf->mime == "application/pdf");
}

void test_sniffing() {
    const TempDir dir;

    const auto pdf = mps::core::sniff(dir.file("a.pdf", "%PDF-1.7\n..."));
    CHECK(pdf.status == mps::core::SniffStatus::Ok);
    CHECK(pdf.kind == DocumentKind::Pdf);

    const auto docx = mps::core::sniff(dir.file(
        "a.docx", std::string("PK\x03\x04", 4) + "[Content_Types].xml word/document.xml"));
    CHECK(docx.kind == DocumentKind::Text);

    const auto xlsx = mps::core::sniff(dir.file(
        "a.xlsx", std::string("PK\x03\x04", 4) + "[Content_Types].xml xl/workbook.xml"));
    CHECK(xlsx.kind == DocumentKind::Spreadsheet);

    const auto ods = mps::core::sniff(dir.file(
        "a.ods", std::string("PK\x03\x04", 4) +
                     "mimetypeapplication/vnd.oasis.opendocument.spreadsheet"));
    CHECK(ods.kind == DocumentKind::Spreadsheet);

    const auto svg = mps::core::sniff(
        dir.file("a.svg", "<?xml version=\"1.0\"?><svg xmlns=\"http://www.w3.org/2000/svg\"/>"));
    CHECK(svg.kind == DocumentKind::Drawing);

    const auto ole2 = mps::core::sniff(
        dir.file("legacy.doc", std::string("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8)));
    CHECK(ole2.status == mps::core::SniffStatus::Ok);
    CHECK(ole2.kind == DocumentKind::Unknown);  // resolved by extension later

    const auto plain = mps::core::sniff(dir.file("a.txt", "hello world"));
    CHECK(plain.status == mps::core::SniffStatus::Ok);
    CHECK(plain.kind == DocumentKind::Unknown);

    const auto missing = mps::core::sniff(dir.file("a.txt", "x").parent_path() / "nope.pdf");
    CHECK(missing.status == mps::core::SniffStatus::NotAFile);
}

void test_probe_and_open() {
    const TempDir dir;

    const auto text = mps::core::probe(dir.file("notes.txt", "line one\nline two\n"));
    CHECK(text.has_value());
    CHECK(text && text->kind == DocumentKind::Text);
    CHECK(text && text->title == "notes");
    CHECK(text && text->mime == "text/plain");
    CHECK(text && text->size_bytes == 18);

    // Content sniffing outranks a misleading extension.
    const auto mislabelled = mps::core::probe(dir.file("report.bin", "%PDF-1.4\n"));
    CHECK(mislabelled.has_value());
    CHECK(mislabelled && mislabelled->kind == DocumentKind::Pdf);

    // Inconclusive header falls back to the extension (legacy OLE2 .doc).
    const auto legacy = mps::core::probe(
        dir.file("old.doc", std::string("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8)));
    CHECK(legacy.has_value());
    CHECK(legacy && legacy->kind == DocumentKind::Text);
    CHECK(legacy && legacy->mime == "application/msword");

    CHECK(!mps::core::probe(dir.file("x.txt", "x").parent_path() / "absent.odt").has_value());

    auto document = mps::core::Document::open(dir.file("deck.pptx", "PK\x03\x04ppt/slides"));
    CHECK(document.has_value());
    CHECK(document && document->kind() == DocumentKind::Presentation);
    CHECK(document && document->mime() ==
                            "application/vnd.openxmlformats-officedocument."
                            "presentationml.presentation");
    CHECK(document && document->path().filename() == "deck.pptx");

    CHECK(!mps::core::Document::open(dir.file("y.txt", "y").parent_path() / "gone").has_value());
}

void test_capabilities() {
    const auto caps = mps::core::capabilities();
    CHECK(caps.text);
    CHECK(caps.spreadsheet);
    CHECK(caps.presentation);
    CHECK(caps.pdf);
    CHECK(caps.drawing);
}

void test_kind_names() {
    CHECK(mps::core::to_string(DocumentKind::Text) == "text");
    CHECK(mps::core::to_string(DocumentKind::Pdf) == "pdf");
    CHECK(mps::core::to_string(DocumentKind::Unknown) == "unknown");
}

}  // namespace

int main() {
    test_version();
    test_format_table();
    test_extension_classification();
    test_sniffing();
    test_probe_and_open();
    test_capabilities();
    test_kind_names();

    std::printf("mps_core %s: %d checks, %d failure(s)\n",
                std::string(mps::core::version_string()).c_str(), g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
