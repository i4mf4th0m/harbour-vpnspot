Name:           harbour-vpnspot
Version:        0.1.0
Release:        1
Summary:        Sailfish OS settings for sharing a VPN over Wi-Fi
License:        LicenseRef-All-Rights-Reserved
Source0:        %{name}-%{version}.tar.bz2
BuildArch:      noarch
Requires:       jolla-settings

%description
Settings page and Top Menu switch for VPN hotspot sharing on Sailfish OS.
This initial UI has no networking backend.

%prep
%setup -q

%build

%install
install -Dm644 settings/vpnspot.json %{buildroot}%{_datadir}/jolla-settings/entries/vpnspot.json
install -d %{buildroot}%{_datadir}/jolla-settings/pages/vpnspot
install -m644 settings/*.qml %{buildroot}%{_datadir}/jolla-settings/pages/vpnspot/

%files
%{_datadir}/jolla-settings/entries/vpnspot.json
%{_datadir}/jolla-settings/pages/vpnspot/
