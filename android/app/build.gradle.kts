import org.jetbrains.kotlin.gradle.dsl.JvmTarget

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

val repoRoot: File = rootProject.projectDir.parentFile
val coreDir: File = repoRoot.resolve("core")
val thirdPartyDir: File = repoRoot.resolve("third_party")
val mupdfRoot: File = thirdPartyDir.resolve("mupdf-android")
val supportedAbis = listOf("arm64-v8a", "armeabi-v7a")

android {
    namespace = "com.m5dev.mpsoffice"
    compileSdk = 35
    ndkVersion = "27.2.12479018"

    defaultConfig {
        applicationId = "com.m5dev.mpsoffice"
        minSdk = 24
        targetSdk = 35
        versionCode = 3
        versionName = "0.3.0"

        ndk {
            abiFilters += supportedAbis
        }

        externalNativeBuild {
            cmake {
                arguments += listOf(
                    "-DMPS_CORE_DIR=$coreDir",
                    "-DMPS_THIRD_PARTY_DIR=$thirdPartyDir",
                    "-DMPS_CORE_BUILD_TESTS=OFF",
                    "-DMPS_WERROR=ON"
                )
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    buildFeatures {
        compose = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
    }

    packaging {
        resources {
            excludes += "/META-INF/{AL2.0,LGPL2.1}"
        }
    }
}

kotlin {
    compilerOptions {
        jvmTarget.set(JvmTarget.JVM_17)
    }
}

val checkMupdfPrebuilts = tasks.register("checkMupdfPrebuilts") {
    description = "Fails early when the MuPDF Android prebuilts are absent."
    doFirst {
        val missing = supportedAbis.filterNot { abi ->
            mupdfRoot.resolve("$abi/lib/libmupdf.a").exists()
        }
        if (missing.isNotEmpty()) {
            throw GradleException(
                "MuPDF prebuilts are missing for ${missing.joinToString()}. " +
                    "Run android/scripts/build-mupdf-android.sh first."
            )
        }
    }
}

tasks.named("preBuild").configure { dependsOn(checkMupdfPrebuilts) }

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2024.12.01")
    implementation(composeBom)

    implementation("androidx.core:core-ktx:1.15.0")
    implementation("androidx.activity:activity-compose:1.9.3")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.7")
    implementation("androidx.lifecycle:lifecycle-runtime-compose:2.8.7")
    implementation("androidx.lifecycle:lifecycle-viewmodel-compose:2.8.7")

    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-graphics")
    implementation("androidx.compose.ui:ui-tooling-preview")
    implementation("androidx.compose.material3:material3")

    debugImplementation("androidx.compose.ui:ui-tooling")
}
