# OpenVR SDK header

`openvr.h` is Valve's OpenVR SDK header, unmodified, from
[ValveSoftware/openvr v2.15.6](https://github.com/ValveSoftware/openvr/tree/v2.15.6/headers)
(sha256 `1e6ed57199896cc1f7c5484e50fa18955e97be15be690beb28d998c877ead7fd`), under the BSD
3-clause license in `LICENSE`. The PC install builds the Monitors helper against it, so a PC needs
no OpenVR SDK installed; `libopenvr_api.so` still comes from SteamVR. The Frame builds against the
header SteamOS provides.
