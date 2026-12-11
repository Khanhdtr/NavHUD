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
        versionCode = 1
        versionName = "0.1"
    }
    buildTypes {
        debug { isMinifyEnabled = false }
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
