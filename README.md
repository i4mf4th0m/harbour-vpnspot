# harbour-vpnspot

Sailfish OS settings for sharing an existing VPN with Wi-Fi hotspot clients,
including while the phone itself is connected over Wi-Fi (STA+AP).

The initial package registers a Settings page and a disabled Top Menu switch.
The networking service is not yet integrated. Local device-test scripts under
`local-test/` are excluded from Git and the RPM.

## Build

From the project directory inside the Sailfish Platform SDK, build for an
installed target:

```sh
mb2 -t <target> build
```

The resulting RPM is placed under `RPMS/`.
