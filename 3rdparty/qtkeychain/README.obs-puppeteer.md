# QtKeychain, bundled

[QtKeychain](https://github.com/frankosterfeld/qtkeychain) 0.18.0 (commit
`e86bc3cbb50b172be61ed857803a372412b6ad85`), under the BSD 3-Clause licence in
`COPYING`. It keeps remembered passwords in the system keychain.

Only the sources for Linux, Windows and macOS are copied, unmodified, from
upstream's `qtkeychain/` directory, with `COPYING`, `ReadMe.md` and `ChangeLog`.
`CMakeLists.txt` is ours and replaces upstream's.

Bundled rather than taken from the system because we need 0.16 or later, for
choosing the keyring with `QTKEYCHAIN_BACKEND`, and Debian and Ubuntu ship older
versions. The release builds would need it anyway: the AppImage uses its own Qt,
and the portable Windows build a static one. An option to use the system's
QtKeychain can come once Debian and Ubuntu ship 0.16 or later.

To update: copy the same files from the new release over these, check upstream's
`qtkeychain/CMakeLists.txt` for new sources or definitions, and update the version
and commit above.
