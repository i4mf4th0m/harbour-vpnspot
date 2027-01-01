# VPNspot project context

The first public beta is tagged `v0.3-beta`; its RPM version-release is
`0.3-1`. The maintainer tested all features on the Jolla Phone 2026 and found
no major bugs. No other phone has been tested. See the [README](../README.md#build)
for the exact SDK target and build command.

## Decisions worth preserving

- The QML app, cover and Top Menu switch use the same native Qt/C++ system
  service. Closing the app must leave sharing active. The app is launched
  from the app grid; the Top Menu shortcut does not require a separate page
  in the system Settings list.
- Older installations saved only the derived WPA key. It still works for the
  original SSID, but cannot supply the password to the eye toggle. Re-entering
  the password once enables that feature. Keep the passphrase out of logs
  and routine status snapshots.
- Publish from `i4mf4th0m/harbour-vpnspot`. Local device tests, commented
  source copies and generated build products do not belong in the source tree
  published on GitHub.

## Previous build and packaging diagnostics

These are historical findings, not outstanding issues. The Sailfish build
used `TreatErrorsAsWarnings`: an RPM could be produced even with lint errors.

| Diagnostic or symptom | Cause and resolution |
| --- | --- |
| `%install` could not find `app/harbour-vpnspot.desktop` | Compilation from a separate build directory succeeded, but the spec's relative install paths did not resolve there. Run `mb2` from the project root, without a trailing `..`. |
| Local Qt6 build failed when testing `-pie` alone | Qt also required position-independent object code. Keep `-fPIC` in `QMAKE_CXXFLAGS` and `-pie` in `QMAKE_LFLAGS`; they apply to different build steps. |
| `no-changelogname-tag` | Add a `%changelog` entry with date, author (`Hajdu Tamás Márk`) and version-release. |
| `explicit-lib-dependency libsailfishapp` | Require `/usr/bin/sailfish-qml`, the launcher actually used, rather than naming the library package directly. |
| Missing package URL | Set `URL` to the public GitHub repository. |
| Unrecognised license identifier | Replace `LicenseRef-All-Rights-Reserved` with the chosen MIT license and package the full `LICENSE` using `%license`. |
| D-Bus policy under `/etc` not marked as configuration | List the policy file as `%config(noreplace)` in `%files`. |
| Missing application launcher | Package `/usr/bin/harbour-vpnspot` and make the desktop entry's `Exec` refer to it. |
| Unstripped daemon | Strip the installed daemon in `%{buildroot}` with `%{__strip} --strip-unneeded`. |
| `position-independent-executable-suggested /usr/libexec/harbour-vpnspotd` | On aarch64, the regenerated Makefile already had `-pie`, but `make` reused an old `EXEC` binary. `PRE_TARGETDEPS += Makefile` forces a relink when qmake regenerates it. The spec checks for ELF type `DYN` before packaging. A successful host build alone did not catch this. |
| `invalid-version 0.2.0beta` | Use a numeric RPM `Version`; keep “beta” in the description and GitHub release. The intermediate `0.2.0.1` sorted above the earlier `0.2.0beta` test RPM. |
| `description-line-too-long` | The maintainer shortened the `%description` line in `rpm/harbour-vpnspot.spec`. Keep future description lines short or wrap them across physical lines. |
