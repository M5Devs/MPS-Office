# Native methods are resolved by name at runtime; keep the JNI bridge intact.
-keepclasseswithmembernames,includedescriptorclasses class * {
    native <methods>;
}
