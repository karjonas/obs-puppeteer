# Copyright (C) 2026 Jonas Karlsson
# SPDX-License-Identifier: BSD-3-Clause

# Builds the bundled QtKeychain as a static library. Replaces upstream's
# CMakeLists.txt: only the sources for Linux, Windows and macOS, and no install
# rules, tests, translations or shared library.

add_library(qtkeychain STATIC
    qtkeychain/keychain.h
    qtkeychain/keychain_p.h
    qtkeychain/keychain.cpp
)

# The sources include <qtkeychain/keychain.h>, and keychain_p.h the generated
# kwallet_interface.h.
target_include_directories(qtkeychain
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/qtkeychain ${CMAKE_CURRENT_BINARY_DIR}
)

# Static, so there is nothing to export.
target_compile_definitions(qtkeychain PUBLIC QTKEYCHAIN_NO_EXPORT)
set_target_properties(qtkeychain PROPERTIES AUTOMOC ON)
target_link_libraries(qtkeychain PUBLIC Qt6::Core)

if(WIN32)
    # Windows' Credential Manager. Without USE_CREDENTIAL_STORE upstream
    # encrypts with DPAPI into QSettings instead.
    target_sources(qtkeychain PRIVATE qtkeychain/keychain_win.cpp)
    target_compile_definitions(qtkeychain PRIVATE USE_CREDENTIAL_STORE=1 UNICODE)
    target_link_libraries(qtkeychain PRIVATE crypt32)
elseif(APPLE)
    # OBJCXX is enabled by the top-level CMakeLists.txt.
    target_sources(qtkeychain PRIVATE qtkeychain/keychain_apple.mm)
    target_link_libraries(qtkeychain PRIVATE "-framework Foundation" "-framework Security")
elseif(UNIX)
    # KWallet over D-Bus always; the Secret Service (GNOME Keyring, KeePassXC,
    # newer KWallet) through libsecret when its headers are found.
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    qt6_add_dbus_interface(kwallet_sources
        ${CMAKE_CURRENT_SOURCE_DIR}/qtkeychain/org.kde.KWallet.xml
        kwallet_interface KWalletInterface
    )
    target_sources(qtkeychain PRIVATE
        qtkeychain/keychain_unix.cpp
        qtkeychain/gnomekeyring.cpp
        qtkeychain/gnomekeyring_p.h
        qtkeychain/libsecret.cpp
        qtkeychain/libsecret_p.h
        qtkeychain/plaintextstore.cpp
        qtkeychain/plaintextstore_p.h
        ${kwallet_sources}
    )
    target_compile_definitions(qtkeychain PRIVATE KEYCHAIN_DBUS=1)
    target_link_libraries(qtkeychain PRIVATE Qt6::DBus)

    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LIBSECRET IMPORTED_TARGET libsecret-1)
    endif()
    if(LIBSECRET_FOUND)
        # QTKEYCHAIN_HAS_LIBSECRET tells the app it was built with it.
        target_compile_definitions(qtkeychain
            PRIVATE HAVE_LIBSECRET=1
            INTERFACE QTKEYCHAIN_HAS_LIBSECRET)
        target_link_libraries(qtkeychain PRIVATE PkgConfig::LIBSECRET)
    else()
        message(WARNING "libsecret-1 not found: passwords can only be kept in "
                        "KWallet. Install libsecret's development package for "
                        "GNOME Keyring and other Secret Service keyrings.")
    endif()
endif()
