# Keep kotlinx.serialization generated serializers and custom KSerializer objects
-keepattributes *Annotation*, InnerClasses
-keep,includedescriptorclasses class dev.skyone.eventpush.**$$serializer { *; }
-keepclassmembers class dev.skyone.eventpush.** {
    *** Companion;
}
-keepclasseswithmembers class dev.skyone.eventpush.** {
    kotlinx.serialization.KSerializer serializer(...);
}
-keep class dev.skyone.eventpush.events.types.BackupStatusSerializer { *; }
-keep class dev.skyone.eventpush.events.types.BackupTaskStatusSerializer { *; }

# Keep UnifiedPush connector components and Brotli decoder
-keep class * extends org.unifiedpush.android.connector.PushService { *; }
-keep class * extends org.unifiedpush.android.connector.MessagingReceiver { *; }
-keep class org.unifiedpush.android.connector.** { *; }
-keep class org.brotli.dec.** { *; }
