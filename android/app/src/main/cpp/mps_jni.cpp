// SPDX-License-Identifier: GPL-3.0-or-later
//
// JNI bridge between Kotlin (MpsPdfNative) and the mps::pdf C++ layer.
//
// Rendering goes straight into an android.graphics.Bitmap: MuPDF hands us
// RGBA8888 bytes, which is exactly the in-memory layout of ARGB_8888, so the
// copy into the locked pixel buffer is a row-wise memcpy honouring the
// bitmap's stride.
#include <jni.h>

#include <android/bitmap.h>
#include <android/log.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <exception>
#include <string>
#include <vector>

#include "mps_pdf.hpp"

namespace {

constexpr const char* kLogTag = "MpsPdfNative";

mps::pdf::PdfDocument* as_document(jlong handle) {
    return reinterpret_cast<mps::pdf::PdfDocument*>(static_cast<std::intptr_t>(handle));
}

jlong to_handle(mps::pdf::PdfDocument* document) {
    return static_cast<jlong>(reinterpret_cast<std::intptr_t>(document));
}

void throw_runtime_exception(JNIEnv* env, const char* message) {
    if (env->ExceptionCheck()) {
        return;
    }
    jclass exception_class = env->FindClass("java/lang/RuntimeException");
    if (exception_class == nullptr) {
        return;
    }
    env->ThrowNew(exception_class, message);
    env->DeleteLocalRef(exception_class);
}

void append_utf8(std::string& out, std::uint32_t code_point) {
    if (code_point <= 0x7FU) {
        out.push_back(static_cast<char>(code_point));
    } else if (code_point <= 0x7FFU) {
        out.push_back(static_cast<char>(0xC0U | (code_point >> 6)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    } else if (code_point <= 0xFFFFU) {
        out.push_back(static_cast<char>(0xE0U | (code_point >> 12)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    } else {
        out.push_back(static_cast<char>(0xF0U | (code_point >> 18)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 12) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | ((code_point >> 6) & 0x3FU)));
        out.push_back(static_cast<char>(0x80U | (code_point & 0x3FU)));
    }
}

/// Decodes UTF-16 (JNI's representation) into UTF-8, which is what MuPDF
/// expects for paths and search terms.
std::string to_utf8(JNIEnv* env, jstring value) {
    if (value == nullptr) {
        return {};
    }
    const jsize length = env->GetStringLength(value);
    if (length <= 0) {
        return {};
    }

    std::vector<jchar> utf16(static_cast<std::size_t>(length));
    env->GetStringRegion(value, 0, length, utf16.data());

    std::string out;
    out.reserve(static_cast<std::size_t>(length));
    for (jsize index = 0; index < length; ++index) {
        std::uint32_t code_point = utf16[static_cast<std::size_t>(index)];
        if (code_point >= 0xD800U && code_point <= 0xDBFFU && index + 1 < length) {
            const std::uint32_t low = utf16[static_cast<std::size_t>(index) + 1];
            if (low >= 0xDC00U && low <= 0xDFFFU) {
                code_point = 0x10000U + ((code_point - 0xD800U) << 10) + (low - 0xDC00U);
                ++index;
            }
        }
        append_utf8(out, code_point);
    }
    return out;
}

/// Encodes UTF-8 into a Java string without going through NewStringUTF, which
/// would choke on four-byte sequences and embedded nulls.
jstring from_utf8(JNIEnv* env, const std::string& text) {
    std::vector<jchar> utf16;
    utf16.reserve(text.size());

    const auto* bytes = reinterpret_cast<const unsigned char*>(text.data());
    const std::size_t length = text.size();
    std::size_t index = 0;
    while (index < length) {
        const unsigned char lead = bytes[index];
        std::uint32_t code_point = 0xFFFDU;
        std::size_t width = 1;

        if (lead < 0x80U) {
            code_point = lead;
        } else if ((lead & 0xE0U) == 0xC0U) {
            code_point = lead & 0x1FU;
            width = 2;
        } else if ((lead & 0xF0U) == 0xE0U) {
            code_point = lead & 0x0FU;
            width = 3;
        } else if ((lead & 0xF8U) == 0xF0U) {
            code_point = lead & 0x07U;
            width = 4;
        }

        if (index + width > length) {
            code_point = 0xFFFDU;
            width = 1;
        } else {
            for (std::size_t offset = 1; offset < width; ++offset) {
                const unsigned char continuation = bytes[index + offset];
                if ((continuation & 0xC0U) != 0x80U) {
                    code_point = 0xFFFDU;
                    width = 1;
                    break;
                }
                code_point = (code_point << 6) | (continuation & 0x3FU);
            }
        }
        index += width;

        if (code_point >= 0x10000U) {
            const std::uint32_t adjusted = code_point - 0x10000U;
            utf16.push_back(static_cast<jchar>(0xD800U + (adjusted >> 10)));
            utf16.push_back(static_cast<jchar>(0xDC00U + (adjusted & 0x3FFU)));
        } else {
            utf16.push_back(static_cast<jchar>(code_point));
        }
    }

    if (utf16.empty()) {
        return env->NewString(nullptr, 0);
    }
    return env->NewString(utf16.data(), static_cast<jsize>(utf16.size()));
}

jobject create_argb8888_bitmap(JNIEnv* env, jint width, jint height) {
    jclass bitmap_class = env->FindClass("android/graphics/Bitmap");
    if (bitmap_class == nullptr) {
        return nullptr;
    }
    jclass config_class = env->FindClass("android/graphics/Bitmap$Config");
    if (config_class == nullptr) {
        env->DeleteLocalRef(bitmap_class);
        return nullptr;
    }

    jobject config = nullptr;
    const jfieldID config_field =
        env->GetStaticFieldID(config_class, "ARGB_8888", "Landroid/graphics/Bitmap$Config;");
    if (config_field != nullptr) {
        config = env->GetStaticObjectField(config_class, config_field);
    }

    jobject bitmap = nullptr;
    if (config != nullptr) {
        const jmethodID create = env->GetStaticMethodID(
            bitmap_class, "createBitmap",
            "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;");
        if (create != nullptr) {
            bitmap = env->CallStaticObjectMethod(bitmap_class, create, width, height, config);
        }
        env->DeleteLocalRef(config);
    }

    env->DeleteLocalRef(config_class);
    env->DeleteLocalRef(bitmap_class);
    return bitmap;
}

/// Copies a rendered page into a locked ARGB_8888 bitmap.
bool blit_into_bitmap(JNIEnv* env, jobject bitmap, const mps::pdf::RenderedPage& page) {
    AndroidBitmapInfo info{};
    if (AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS) {
        return false;
    }
    if (info.format != ANDROID_BITMAP_FORMAT_RGBA_8888) {
        return false;
    }
    if (static_cast<int>(info.width) != page.width ||
        static_cast<int>(info.height) != page.height) {
        return false;
    }

    void* pixels = nullptr;
    if (AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) {
        return false;
    }

    auto* destination = static_cast<std::uint8_t*>(pixels);
    const std::size_t row_bytes = static_cast<std::size_t>(page.width) * 4U;
    mps::pdf::copy_rgba_rows(page.rgba.data(), static_cast<std::size_t>(page.stride),
                             destination, static_cast<std::size_t>(info.stride), row_bytes,
                             static_cast<std::size_t>(page.height));

    AndroidBitmap_unlockPixels(env, bitmap);
    return true;
}

}  // namespace

extern "C" {

JNIEXPORT jlong JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativeOpen(JNIEnv* env, jclass, jstring path) {
    try {
        const std::string native_path = to_utf8(env, path);
        if (native_path.empty()) {
            throw_runtime_exception(env, "Empty document path");
            return 0;
        }
        auto opened = mps::pdf::PdfDocument::open(native_path);
        if (!opened) {
            throw_runtime_exception(env, std::string(mps::pdf::last_error()).c_str());
            return 0;
        }
        auto* document = new mps::pdf::PdfDocument(std::move(*opened));
        __android_log_print(ANDROID_LOG_INFO, kLogTag, "opened %s (%d pages)",
                            native_path.c_str(), document->page_count());
        return to_handle(document);
    } catch (const std::exception& error) {
        throw_runtime_exception(env, error.what());
        return 0;
    }
}

JNIEXPORT void JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativeClose(JNIEnv*, jclass, jlong handle) {
    delete as_document(handle);
}

JNIEXPORT jint JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativePageCount(JNIEnv*, jclass, jlong handle) {
    auto* document = as_document(handle);
    return document == nullptr ? 0 : static_cast<jint>(document->page_count());
}

JNIEXPORT jfloatArray JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativePageSize(JNIEnv* env, jclass, jlong handle,
                                                     jint page_index) {
    try {
        auto* document = as_document(handle);
        if (document == nullptr) {
            return nullptr;
        }
        const auto size = document->page_size(page_index);
        if (!size) {
            throw_runtime_exception(env, std::string(mps::pdf::last_error()).c_str());
            return nullptr;
        }
        const jfloat values[2] = {static_cast<jfloat>(size->width),
                                  static_cast<jfloat>(size->height)};
        jfloatArray result = env->NewFloatArray(2);
        if (result != nullptr) {
            env->SetFloatArrayRegion(result, 0, 2, values);
        }
        return result;
    } catch (const std::exception& error) {
        throw_runtime_exception(env, error.what());
        return nullptr;
    }
}

JNIEXPORT jobject JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativeRenderPage(JNIEnv* env, jclass, jlong handle,
                                                       jint page_index, jfloat scale) {
    try {
        auto* document = as_document(handle);
        if (document == nullptr) {
            return nullptr;
        }
        auto page = document->render_page(page_index, scale);
        if (!page) {
            throw_runtime_exception(env, std::string(mps::pdf::last_error()).c_str());
            return nullptr;
        }
        jobject bitmap = create_argb8888_bitmap(env, static_cast<jint>(page->width),
                                                static_cast<jint>(page->height));
        if (bitmap == nullptr) {
            return nullptr;
        }
        if (!blit_into_bitmap(env, bitmap, *page)) {
            env->DeleteLocalRef(bitmap);
            throw_runtime_exception(env, "Could not write into the target bitmap");
            return nullptr;
        }
        return bitmap;
    } catch (const std::exception& error) {
        throw_runtime_exception(env, error.what());
        return nullptr;
    }
}

JNIEXPORT jstring JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativeExtractText(JNIEnv* env, jclass, jlong handle,
                                                        jint page_index) {
    try {
        auto* document = as_document(handle);
        if (document == nullptr) {
            return nullptr;
        }
        const auto text = document->extract_text(page_index);
        if (!text) {
            throw_runtime_exception(env, std::string(mps::pdf::last_error()).c_str());
            return nullptr;
        }
        return from_utf8(env, *text);
    } catch (const std::exception& error) {
        throw_runtime_exception(env, error.what());
        return nullptr;
    }
}

/// Returns [page, x0, y0, x1, y1, page, x0, ...] in PDF points.
JNIEXPORT jfloatArray JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativeSearch(JNIEnv* env, jclass, jlong handle,
                                                   jstring query) {
    try {
        auto* document = as_document(handle);
        if (document == nullptr) {
            return nullptr;
        }
        const std::string needle = to_utf8(env, query);
        const auto hits = document->search(needle);
        if (hits.empty()) {
            return env->NewFloatArray(0);
        }
        std::vector<jfloat> packed;
        packed.reserve(hits.size() * 5U);
        for (const auto& hit : hits) {
            packed.push_back(static_cast<jfloat>(hit.page_index));
            packed.push_back(static_cast<jfloat>(hit.x0));
            packed.push_back(static_cast<jfloat>(hit.y0));
            packed.push_back(static_cast<jfloat>(hit.x1));
            packed.push_back(static_cast<jfloat>(hit.y1));
        }
        jfloatArray result = env->NewFloatArray(static_cast<jsize>(packed.size()));
        if (result != nullptr) {
            env->SetFloatArrayRegion(result, 0, static_cast<jsize>(packed.size()),
                                     packed.data());
        }
        return result;
    } catch (const std::exception& error) {
        throw_runtime_exception(env, error.what());
        return nullptr;
    }
}

JNIEXPORT jstring JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativeLastError(JNIEnv* env, jclass) {
    return from_utf8(env, std::string(mps::pdf::last_error()));
}

JNIEXPORT jstring JNICALL
Java_com_m5dev_mpsoffice_pdf_MpsPdfNative_nativeBackendVersion(JNIEnv* env, jclass) {
    return from_utf8(env, std::string(mps::pdf::backend_version()));
}

}  // extern "C"
