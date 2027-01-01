# harbour-vpnspot

Sailfish OS settings for sharing an existing VPN with Wi-Fi hotspot clients,
including while the phone itself is connected over Wi-Fi (STA+AP).

Open **VPN hotspot** from the app grid. Connect the phone
to Wi-Fi, leave the native hotspot off, and connect the desired VPN in
Sailfish settings. Select that profile in the app. In the pull-down **Settings**
menu, set a WPA2 password before the first start. The profile must advertise
a usable IPv4 DNS server. The optional time limit starts when sharing is ready.
Closing the UI leaves sharing active; **Stop** ends it.

The UI lists associated stations by MAC address. Bluetooth, Ethernet and USB
are reserved for later. In the Top Menu shortcut, red means there is no usable
configuration (a tap opens the app), yellow means inactive and green means
sharing; a tap switches between the two. Press and hold to open the settings. IPv4 clients use a private `/24`; the kill switch is always on and
IPv6 forwarding is blocked. From **Settings → Application log** you can read
the current service's last 150 messages.

The standalone QML launcher opens `settings/VpnSpotPage.qml`.
The Qt/C++ system D-Bus service (`backend/main.cpp`) checks the calling user's
active seat, persists settings under `/var/lib/harbour-vpnspot/`, and owns
the sharing timer and worker. The same executable runs `backend/wifi.cpp`
in a separate worker process, following the Jolla Phone 2026 STA+AP sequence.
`backend/connman.cpp` resolves the selected ConnMan object path via Qt D-Bus;
the worker configures the AP via the system supplicant. Each run removes its own
network settings on stop. The passphrase and derived WPA key are kept in a
root-only file. The settings page requests the passphrase separately; the
periodic status snapshot never includes it. Older installations stored only
the derived key. Sharing still works with that key; re-enter the password
once to make it viewable.


## Build

From the project directory inside the Sailfish Platform SDK, build for an
installed target:

```sh
mb2 -t <target> build
```

The resulting RPM is placed under `RPMS/`.
