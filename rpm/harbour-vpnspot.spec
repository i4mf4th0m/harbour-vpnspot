Name:           harbour-vpnspot
Version:        0.3
Release:        1
Summary:        Sailfish OS settings for sharing a VPN over Wi-Fi
License:        MIT
URL:            https://github.com/i4mf4th0m/harbour-vpnspot
Source0:        %{name}-%{version}.tar.bz2
BuildRequires:  binutils
BuildRequires:  pkgconfig(Qt5Core)
BuildRequires:  pkgconfig(Qt5DBus)
BuildRequires:  pkgconfig(Qt5Network)
BuildRequires:  pkgconfig(libcrypto)
BuildRequires:  pkgconfig(libsystemd)
Requires:       jolla-settings
Requires:       /usr/bin/sailfish-qml
Requires:       nemo-qml-plugin-dbus-qt5
Requires:       dnsmasq
Requires:       iw
Requires:       iproute
Requires:       iptables
Requires:       wpa_supplicant

%description
Beta release of VPNspot. Share a connected Sailfish VPN over WiFi (STA+AP)

%prep
%setup -q

%build
%qmake5 backend/vpnspot.pro
make %{?_smp_mflags}
LC_ALL=C readelf -h harbour-vpnspotd | grep -Eq 'Type:[[:space:]]+DYN([[:space:]]|$)' || {
    echo "Expected a PIE daemon; refusing to package a non-PIE executable." >&2
    exit 1
}

%install
install -Dm755 app/harbour-vpnspot %{buildroot}%{_bindir}/%{name}
install -Dm644 app/harbour-vpnspot.desktop %{buildroot}%{_datadir}/applications/%{name}.desktop
install -Dm644 app/harbour-vpnspot.qml %{buildroot}%{_datadir}/%{name}/qml/%{name}.qml
for size in 86x86 108x108 128x128 172x172; do
    install -Dm644 icons/$size/%{name}.png %{buildroot}%{_datadir}/icons/hicolor/$size/apps/%{name}.png
done
install -Dm755 harbour-vpnspotd %{buildroot}/usr/libexec/harbour-vpnspotd
%{__strip} --strip-unneeded %{buildroot}/usr/libexec/harbour-vpnspotd
install -Dm644 backend/harbour-vpnspot.service %{buildroot}%{_unitdir}/harbour-vpnspot.service
install -Dm644 backend/org.sailfishos.VpnSpot.service %{buildroot}%{_datadir}/dbus-1/system-services/org.sailfishos.VpnSpot.service
install -Dm644 backend/org.sailfishos.VpnSpot.conf %{buildroot}%{_sysconfdir}/dbus-1/system.d/org.sailfishos.VpnSpot.conf
install -Dm644 app/org.sailfishos.VpnSpotUi.service %{buildroot}%{_datadir}/dbus-1/services/org.sailfishos.VpnSpotUi.service
install -d %{buildroot}%{_datadir}/%{name}/icons
install -m644 icons/vpnspot-*.svg %{buildroot}%{_datadir}/%{name}/icons/
install -Dm644 settings/vpnspot.json %{buildroot}%{_datadir}/jolla-settings/entries/vpnspot.json
install -d %{buildroot}%{_datadir}/jolla-settings/pages/vpnspot
install -m644 settings/*.qml %{buildroot}%{_datadir}/jolla-settings/pages/vpnspot/

%post
systemctl daemon-reload || :
if [ "$1" -gt 1 ]; then
    systemctl try-restart harbour-vpnspot.service || :
fi

%preun
if [ "$1" -eq 0 ]; then
    systemctl stop harbour-vpnspot.service || :
fi

%postun
systemctl daemon-reload || :

%files
%license LICENSE
%{_bindir}/%{name}
/usr/libexec/harbour-vpnspotd
%{_datadir}/applications/%{name}.desktop
%{_datadir}/icons/hicolor/*/apps/%{name}.png
%{_unitdir}/harbour-vpnspot.service
%{_datadir}/dbus-1/system-services/org.sailfishos.VpnSpot.service
%{_datadir}/dbus-1/services/org.sailfishos.VpnSpotUi.service
%config(noreplace) %{_sysconfdir}/dbus-1/system.d/org.sailfishos.VpnSpot.conf
%{_datadir}/%{name}/
%{_datadir}/jolla-settings/entries/vpnspot.json
%{_datadir}/jolla-settings/pages/vpnspot/

%changelog
* Fri Jan 01 2027 Hajdu Tamás Márk - 0.3-1
- First public beta of VPNspot.

* Fri Jan 01 2027 Hajdu Tamás Márk - 0.2.0.1-4
- VPNspot: working Top Menu switch with a smaller status lamp.

* Fri Jan 01 2027 Hajdu Tamás Márk - 0.2.0.1-3
- VPNspot: editable hotspot password and left-aligned clients with DHCP names and addresses.

* Fri Jan 01 2027 Hajdu Tamás Márk - 0.2.0.1-2
- VPNspot: show hotspot settings and station events, tolerate transient AP status timeouts.

* Fri Jan 01 2027 Hajdu Tamás Márk - 0.2.0.1-1
- VPNspot beta: use a numeric RPM version and relink the daemon when build flags change.

* Fri Jan 01 2027 Hajdu Tamás Márk - 0.2.0beta-2
- VPNspot: MIT license, packaged QML launcher and position-independent daemon.

* Fri Jan 01 2027 Hajdu Tamás Márk - 0.2.0beta-1
- VPNspot: első béta kiadás.
