cmake_minimum_required(VERSION 3.24)

project(eventpush VERSION 1.0.0 LANGUAGES CXX)
set(EVENTPUSH_VERSION "1.0.0-rc.1")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(GNUInstallDirs)

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Quick
    QuickControls2
    Qml
    Sql
    Network
    DBus
    Test
)
find_package(KUnifiedPush REQUIRED)
find_package(KF6Notifications REQUIRED)
find_package(KF6StatusNotifierItem REQUIRED)
find_package(KF6DBusAddons REQUIRED)
find_package(KF6Kirigami REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(BROTLIDEC REQUIRED IMPORTED_TARGET libbrotlidec)
pkg_check_modules(BROTLIENC IMPORTED_TARGET libbrotlienc)

qt_standard_project_setup(REQUIRES 6.8)

# Core static library shared by the app and unit tests (no GUI / KUnifiedPush dependency)
add_library(eventpush_core STATIC
    src/crypto/DeviceIdentityCrypto.h
    src/crypto/DeviceIdentityCrypto.cpp
    src/crypto/WebPushCrypto.h
    src/crypto/WebPushCrypto.cpp
    src/data/prefs/AppPreferences.h
    src/data/prefs/AppPreferences.cpp
    src/data/db/MessageEntity.h
    src/data/db/MessageRepository.h
    src/data/db/MessageRepository.cpp
    src/data/db/RetentionCleaner.h
    src/data/db/RetentionCleaner.cpp
    src/data/network/GatewayApiClient.h
    src/data/network/GatewayApiClient.cpp
    src/events/PayloadFrame.h
    src/events/PayloadFrame.cpp
    src/events/EventEnvelope.h
    src/events/EventEnvelope.cpp
    src/events/EventTypeSpec.h
    src/events/EventTypeRegistry.h
    src/events/EventTypeRegistry.cpp
    src/events/EventDispatcher.h
    src/events/EventDispatcher.cpp
    src/events/types/PlainTextEventSpec.h
    src/events/types/PlainTextEventSpec.cpp
    src/events/types/BackupReportEventSpec.h
    src/events/types/BackupReportEventSpec.cpp
    src/ui/common/Formatters.h
    src/ui/common/Formatters.cpp
)

target_include_directories(eventpush_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(eventpush_core PUBLIC
    Qt6::Core
    Qt6::Sql
    Qt6::Network
    OpenSSL::Crypto
    PkgConfig::BROTLIDEC
)

# Desktop application executable
qt_add_executable(eventpush
    src/main.cpp
    src/AppContainer.h
    src/AppContainer.cpp
    src/push/NotificationHelper.h
    src/push/NotificationHelper.cpp
    src/push/UnifiedPushManager.h
    src/push/UnifiedPushManager.cpp
    src/push/TrayManager.h
    src/push/TrayManager.cpp
    src/ui/models/CategoryListModel.h
    src/ui/models/CategoryListModel.cpp
    src/ui/models/PlainTextListModel.h
    src/ui/models/PlainTextListModel.cpp
    src/ui/models/BackupReportListModel.h
    src/ui/models/BackupReportListModel.cpp
    src/ui/controllers/AppController.h
    src/ui/controllers/AppController.cpp
    src/ui/controllers/SetupController.h
    src/ui/controllers/SetupController.cpp
    src/ui/controllers/SettingsController.h
    src/ui/controllers/SettingsController.cpp
)

target_include_directories(eventpush PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(eventpush PRIVATE
    EVENTPUSH_VERSION="${EVENTPUSH_VERSION}"
)

target_link_libraries(eventpush PRIVATE
    eventpush_core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Qml
    Qt6::DBus
    KUnifiedPush
    KF6::Notifications
    KF6::StatusNotifierItem
    KF6::DBusAddons
)

qt_add_resources(eventpush "eventpush_icons"
    PREFIX "/"
    BASE "resources"
    FILES
        resources/icons/dev.skyone.eventpush.svg
)

qt_add_resources(eventpush "eventpush_notifyrc"
    PREFIX "/knotifications6"
    BASE "resources"
    FILES
        resources/eventpush.notifyrc
)

set(QML_FILES
    src/ui/qml/Main.qml
    src/ui/qml/Theme.qml
    src/ui/qml/SetupView.qml
    src/ui/qml/MainShell.qml
    src/ui/qml/Sidebar.qml
    src/ui/qml/PlainTextPane.qml
    src/ui/qml/BackupPane.qml
    src/ui/qml/SettingsPane.qml
    src/ui/qml/components/AppCard.qml
    src/ui/qml/components/CategoryActions.qml
    src/ui/qml/components/MessageActions.qml
    src/ui/qml/components/SecondaryLabel.qml
    src/ui/qml/components/MessageTypeSettingsDialog.qml
    src/ui/qml/components/BackupTaskRow.qml
)

set_source_files_properties(src/ui/qml/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

foreach(qml_file ${QML_FILES})
    string(REPLACE "src/ui/qml/" "" rel_alias "${qml_file}")
    set_source_files_properties("${qml_file}" PROPERTIES
        QT_RESOURCE_ALIAS "${rel_alias}"
    )
endforeach()

qt_add_qml_module(eventpush
    URI EventPush
    VERSION 1.0
    NO_IMPORT_SCAN
    QML_FILES ${QML_FILES}
)

# Configure desktop and D-Bus activation files
set(EVENTPUSH_EXEC_PATH "${CMAKE_INSTALL_FULL_BINDIR}/eventpush")

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/dev.skyone.eventpush.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/dev.skyone.eventpush.service
    @ONLY
)

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/resources/dev.skyone.eventpush.desktop.in
    ${CMAKE_CURRENT_BINARY_DIR}/dev.skyone.eventpush.desktop
    @ONLY
)

install(TARGETS eventpush
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dev.skyone.eventpush.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services
)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dev.skyone.eventpush.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/resources/eventpush.notifyrc
    DESTINATION ${CMAKE_INSTALL_DATADIR}/knotifications6
)
install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/dev.skyone.eventpush.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

# Unit tests
enable_testing()

function(add_eventpush_test test_name test_src)
    add_executable(${test_name} ${test_src})
    target_link_libraries(${test_name} PRIVATE eventpush_core Qt6::Test)
    add_test(NAME ${test_name} COMMAND ${test_name})
endfunction()

add_eventpush_test(test_crypto tests/test_crypto.cpp)
add_eventpush_test(test_events tests/test_events.cpp)
if(BROTLIENC_FOUND)
    target_link_libraries(test_events PRIVATE PkgConfig::BROTLIENC)
    target_compile_definitions(test_events PRIVATE HAVE_BROTLIENC=1)
endif()
add_eventpush_test(test_formatters tests/test_formatters.cpp)
add_eventpush_test(test_repository tests/test_repository.cpp)
