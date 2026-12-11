plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "com.navhud.mapslogger"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.navhud.mapslogger"
        minSdk = 26
        targetSdk = 35
        // versionCode = major*10000 + minor*100 + patch
        versionCode = 20000
        versionName = "2.0.0"
    }
    buildTypes {
        // debug: thêm công cụ thử nghiệm (src/debug), điều khiển được qua adb
        debug { isMinifyEnabled = false }
        // release: bản để dùng hằng ngày. Ký bằng khoá debug để cài đè qua lại với bản debug.
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName("debug")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions { jvmTarget = "17" }
}

dependencies {
    // Thư viện BLE của Nordic: tự xếp hàng thao tác, tự thử lại, xử lý khác biệt giữa các hãng máy
    implementation("no.nordicsemi.android:ble:2.11.0")
}
