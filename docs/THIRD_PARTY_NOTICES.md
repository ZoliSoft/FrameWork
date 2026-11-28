# Third-party notices

FrameWork is Copyright © 2026 ZoliSoft, licensed under the GNU General Public License, version 3
or later ([LICENSE](LICENSE)). The parts below keep their own licences.

## Also used

- **OpenVR 2.15.6** (Valve, BSD-3-Clause): the header used by Monitors, and on Windows its loader
  `openvr_api.dll`, installed beside the helper with the licence (`native\OPENVR-LICENSE.txt`).
  [Licence](pc/native/openvr/LICENSE) · [Source](https://github.com/ValveSoftware/openvr/tree/v2.15.6)
- **Qt 6.12.0 and PySide6 6.12.0** (LGPL-3.0): the PC app and Monitors use them as separate libraries.
  Qt WebEngine and Qt PDF are included through the 6.12.0.140 wheels.
  [Qt source](https://github.com/qt/qt5/tree/v6.12.0) · [PySide6 source](https://download.qt.io/official_releases/QtForPython/pyside6/PySide6-6.12.0-src/) · [WebEngine source and Chromium notices](https://code.qt.io/cgit/qt/qtwebengine.git/tree/?h=v6.12.0)
- **CPython 3.14.10** (Python Software Foundation License):
  [Build and source](https://github.com/astral-sh/python-build-standalone/releases/tag/20261124). Installed with its licence.
- **Virtual Display Driver 24.12.24** (release 25.7.23; MIT): Windows' virtual monitors, installed only
  when the setup's "Install virtual monitor support" is ticked. Signed by SignPath Foundation.
  [Source and licence](https://github.com/VirtualDrivers/Virtual-Display-Driver/tree/25.7.23)
- **nefcon 1.21.1** (Nefarius Software Solutions, MIT): adds that driver's device during setup.
  [Source and licence](https://github.com/nefarius/nefcon/tree/v1.21.1)
  Both licences are installed in `virtual-monitors\licenses`.
- **Microsoft Visual C++ runtime** (msvcp140*.dll, vcruntime140*.dll): installed beside the Windows
  Monitors helper, as Visual Studio's redistribution terms allow.
- **libei 1.6.0** (MIT): optional portal input for Monitors.
  [Source and licence](https://gitlab.freedesktop.org/libinput/libei/-/tree/1.6.0)
- **AppImage Type 2 runtime** (MIT):
  [Source and licence](https://github.com/AppImage/type2-runtime/tree/20251108)

On Linux, the Qt libraries are in the companion's `runtime` directory. On Windows, the companion's are
in `runtimes\<id>\Lib\site-packages\PySide6` and the Monitors helper's (Qt 6.12.0, MSVC 2022 x64)
beside it in `versions\<version>\app\native`. You can substitute compatible Qt libraries there.
The LGPL text and FrameWork's GPL licence are in `runtime/*/licenses` (Windows: `runtimes\<id>\licenses`).

FrameWork's Controls module (native/gestures.hpp, native/framework_input.cpp) ports code and
thresholds from two MIT-licensed projects. Their licences follow.

## KnockThru

https://github.com/VioletTides/KnockThru (knock detection, calibration and pose rate; its
Steam Frame recordings are fetched for tests by tools/fetch_knock_recordings.sh, not copied).

```
MIT License

Copyright (c) 2026 Robin Anderson

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## frame-aux-shortcuts

https://github.com/sasaken1102r/frame-aux-shortcuts (aux button keymap hand-over, press and
headset-tap detection, the Room View mailbox message, brightness steps).

```
MIT License

Copyright (c) 2026 sasaken1102r and contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
