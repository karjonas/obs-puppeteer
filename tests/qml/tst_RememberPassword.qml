// Copyright (C) 2026 Jonas Karlsson
// SPDX-License-Identifier: GPL-3.0-or-later

import QtQuick
import QtTest
import OBSPuppeteer
import ObsPuppeteerTest

// The form remembers a password once OBS accepts it, if asked to, and fills it
// in when that address is picked again. The keychain is one in memory; see
// tests/qml/main.cpp.
TestCase {
    id: testCase
    name: "ConnectionViewRemembersPassword"
    width: 320
    height: 460
    visible: true
    when: windowShown

    // No authentication: the password is sent but not checked, which is all
    // saving it needs.
    MockObsServerQml {
        id: mockServer

        onRequestReceived: (requestType, requestId, requestData) => {
            sendRequestResponse(requestId, true, {})
        }
    }

    ObsClient {
        id: obs
    }

    ConnectionView {
        id: view
        anchors.fill: parent
        obs: obs
    }

    SignalSpy {
        id: loadedSpy
        target: PasswordStore
        signalName: "loaded"
    }

    function initTestCase() {
        verify(mockServer.start())
    }

    function child(name) {
        const item = findChild(view, name)
        verify(item !== null, name)
        return item
    }

    function setBox(name, checked) {
        const box = child(name)
        box.checked = checked
        box.toggled()
    }

    // Settings persist across runs, so reset them first.
    function init() {
        Keychain.setAvailable(true)
        obs.disconnectFromObs()
        view.forgetConnections()
        setBox("rememberCheckBox", true)
        setBox("rememberPasswordCheckBox", true)
        child("passwordField").text = ""
        loadedSpy.clear()
    }

    function cleanupTestCase() {
        obs.disconnectFromObs()
        view.forgetConnections()
        setBox("rememberPasswordCheckBox", false)
    }

    // Connects from the form, as pressing Connect does.
    function connectFromForm(password) {
        child("hostField").editText = "127.0.0.1"
        child("portField").text = mockServer.port
        child("passwordField").text = password
        view.tryConnect()
        tryVerify(function() { return obs.connectionState === ObsClient.Authenticated })
    }

    function test_the_password_box_needs_the_address_box() {
        const box = child("rememberPasswordCheckBox")
        verify(box.enabled)
        setBox("rememberCheckBox", false)
        verify(!box.enabled)
    }

    function test_saves_the_password_once_obs_accepts_it() {
        connectFromForm("hunter2")
        tryVerify(function() { return PasswordStore.has("127.0.0.1", mockServer.port) })

        PasswordStore.load("127.0.0.1", mockServer.port)
        tryCompare(loadedSpy, "count", 1)
        compare(loadedSpy.signalArguments[0][2], "hunter2")
    }

    // The password changed in OBS: the new one replaces the saved one once OBS
    // accepts it.
    function test_a_new_password_replaces_the_saved_one() {
        PasswordStore.save("127.0.0.1", mockServer.port, "old")
        tryVerify(function() { return PasswordStore.has("127.0.0.1", mockServer.port) })

        connectFromForm("new")
        wait(50) // the save finishes on the next turn of the event loop

        PasswordStore.load("127.0.0.1", mockServer.port)
        tryCompare(loadedSpy, "count", 1)
        compare(loadedSpy.signalArguments[0][2], "new")
    }

    function test_nothing_is_saved_while_unticked() {
        setBox("rememberPasswordCheckBox", false)
        connectFromForm("hunter2")
        wait(50)
        verify(!PasswordStore.has("127.0.0.1", mockServer.port))
    }

    // Connecting unticked, or with no password, forgets the saved one.
    function test_connecting_unticked_forgets_a_saved_password() {
        PasswordStore.save("127.0.0.1", mockServer.port, "old")
        tryVerify(function() { return PasswordStore.has("127.0.0.1", mockServer.port) })

        setBox("rememberPasswordCheckBox", false)
        connectFromForm("hunter2")
        tryVerify(function() { return !PasswordStore.has("127.0.0.1", mockServer.port) })
    }

    function test_connecting_without_a_password_forgets_a_saved_one() {
        PasswordStore.save("127.0.0.1", mockServer.port, "old")
        tryVerify(function() { return PasswordStore.has("127.0.0.1", mockServer.port) })

        connectFromForm("")
        tryVerify(function() { return !PasswordStore.has("127.0.0.1", mockServer.port) })
    }

    // Command-line connections aren't from the form, so their password isn't saved.
    function test_a_connection_not_from_the_form_saves_no_password() {
        obs.connectToObs("127.0.0.1", mockServer.port, "from-the-command-line")
        tryVerify(function() { return obs.connectionState === ObsClient.Authenticated })
        wait(50)
        verify(!PasswordStore.has("127.0.0.1", mockServer.port))
    }

    // Two addresses, with a password saved for the second only.
    function seed() {
        view.rememberConnection("no-password.local", 4455)
        view.rememberConnection("studio-pc.local", 4466)
        PasswordStore.save("studio-pc.local", 4466, "s3cret")
        tryVerify(function() { return PasswordStore.has("studio-pc.local", 4466) })
        return child("hostField")
    }

    function pick(host, index) {
        host.currentIndex = index
        host.editText = host.model[index].host
        host.activated(index)
    }

    function test_picking_an_address_fills_in_its_password() {
        const host = seed()
        pick(host, 0)
        tryCompare(child("passwordField"), "text", "s3cret")

        // An address without one empties what was filled in...
        pick(host, 1)
        compare(child("passwordField").text, "")
    }

    // A filled-in password belongs to its address: typing another host or port
    // drops it, so it isn't sent to a different OBS.
    function test_typing_another_address_drops_a_filled_in_password() {
        const host = seed()
        pick(host, 0)
        const password = child("passwordField")
        tryCompare(password, "text", "s3cret")

        host.editText = "other.local"
        compare(password.text, "")

        pick(host, 0)
        tryCompare(password, "text", "s3cret")
        child("portField").text = "4467"
        compare(password.text, "")
    }

    function test_a_typed_password_is_left_alone() {
        const host = seed()
        const password = child("passwordField")
        password.text = "typed"
        pick(host, 0)
        wait(50)
        compare(password.text, "typed")
        compare(loadedSpy.count, 0)
    }

    function test_forgetting_an_address_forgets_its_password() {
        seed()
        view.forgetConnection("studio-pc.local", 4466)
        verify(!PasswordStore.has("studio-pc.local", 4466))
    }

    // An (i) by the box says where the password is stored, on hover or click.
    function test_the_info_button_names_the_keychain() {
        compare(child("rememberPasswordCheckBox").text, "Remember password")
        const info = child("keychainInfo")
        verify(info.visible)
        verify(info.info.indexOf("Stored in test keychain") === 0)
        verify(!child("unencryptedNote").visible)

        const tip = child("keychainInfoTip")
        verify(!tip.visible)
        mouseClick(info)
        tryVerify(function() { return tip.visible })
        mouseClick(info)
        tryVerify(function() { return !tip.visible })
    }

    // Without a keyring the password is saved in the settings file, and the box
    // and the note under it say so.
    function test_without_a_keychain_it_is_saved_unencrypted_and_says_so() {
        Keychain.setAvailable(false)
        verify(!PasswordStore.secure)
        compare(PasswordStore.keychainName, "")
        compare(child("rememberPasswordCheckBox").text, "Remember password (unencrypted)")
        verify(!child("keychainInfo").visible)
        verify(child("unencryptedNote").visible)

        connectFromForm("plain")
        tryVerify(function() { return PasswordStore.has("127.0.0.1", mockServer.port) })
        PasswordStore.load("127.0.0.1", mockServer.port)
        tryCompare(loadedSpy, "count", 1)
        compare(loadedSpy.signalArguments[0][2], "plain")

        // A keychain turning up changes both back.
        Keychain.setAvailable(true)
        compare(child("rememberPasswordCheckBox").text, "Remember password")
        verify(child("keychainInfo").visible)
        verify(!child("unencryptedNote").visible)
    }
}
