# QQSP 1.9: Windows x64 regex and HTML5 video time fragments

Unofficial community contribution to Sonnix1/Qqsp. Original QQSP and QSP authors retain their copyrights. This is not an official release or a Qt security update.

## 1. Regex crashes

**Observed:** QQSP closed without a QSP error on some games. The crash occurred with the original player and with a codec-enabled QtWebEngine build. Minimal reproducer:

```qsp
*pl $strfind('abc123', '\d+')
```

In the original player `\d` and `\d+` could crash immediately; literal patterns and `[0-9]+` could work initially but crash after a location change. The old bundled Oniguruma uses `unsigned long` for `st_data_t`, a potential pointer-width defect on Windows LLP64 (32-bit long, 64-bit pointer). This is a plausible explanation, not a proven stack-trace root cause.

**Fix:** build Oniguruma 6.9.10 as a static library with the MSVC x64 compiler and dynamic MSVC CRT. Link it instead of the bundled regex objects. Define `ONIG_STATIC` and use the external header. No replacement of QSP 5.7 or rebuild of QtWebEngine. The contribution's qmake mode is opt-in (`CONFIG+=external_oniguruma`), so existing upstream build configurations are preserved. The supplied Windows builder activates the new mode. Upstream default builds are not automatically fixed until they adopt the new library.

## 2. HTML5 video time fragments

**Observed:** plain MP4 playback and JavaScript `currentTime` seeking worked, but `video.mp4#t=10,20` ignored interval boundaries; a space before `#` could prevent resource loading. QQSP strips fragments during local resource resolution, which is correct for physical file lookup, but the custom URL/media pipeline did not reliably enforce timing. QQSP also adds autoplay/loop in its Video Fix path.

**Fix:** inject a media fragment controller before the game header. Recognize direct video `src` and nested source URLs, strip recognized fragments and trim the filename, retain numeric start/end independently, reload and seek when metadata is available. Poll playback position every 50 ms; pause at the end or seek to the beginning for explicit loop. Observe DOM insertions and source changes; clean up timers for removed elements and on page exit. Avoid automatically adding loop to recognized direct video fragment URLs. Ordinary videos without recognized fragments, including explicit inline metadata handlers, are left alone.

Supported: `#t=10`, `#t=10,20`, fractional seconds, `#t=npt:10,20`, optional whitespace and legacy `#10,20`. These are intended capabilities of the tested V3 patch, not a claim that every variation was tested. Polling is not frame accurate. Explicit handlers combined with fragment URLs may compete for playback state; nested source selection, manual seeking, dynamic changes and multiple video elements need further coverage. The legacy whole-file buffering behavior is unchanged.

## 3. Reproduction and regression tests

Use a test MP4 longer than 45 seconds that you have permission to distribute (do not commit proprietary game assets). Save the game before launching. In the starting location:

```qsp
usehtml = 1
*pl $strfind('abc123','\d+')
*pl $strfind('abc123','[0-9]+')
'<video autoplay muted controls src="pic/test.mp4#t=10,20"></video>'
act 'Next':
    gt 'location2'
end
```

In `location2`:

```qsp
*pl $strfind('abc456','\d+')
'<video autoplay muted loop src="pic/test.mp4#t=30,40"></video>'
act 'Repeat':
    gt 'location2'
end
```

Expected: `123`, `123`, `456`; no crash on transition or repeated visits; first clip pauses near 20 s; second loops 30–40 s. Also test a plain URL and this known-good inline workaround separately:

```qsp
usehtml = 1
'<video src="pic/test.mp4" controls muted onloadedmetadata="var v=this;v.currentTime=10;v.play();var timer=setInterval(function(){if(Math.sign(v.currentTime-20)!=-1){v.pause();clearInterval(timer);}},50);"></video>'
```

Local user reported regex crash resolved and V3 interval playback working. The permanent qmake integration prepared for upstream has not yet been compiled or run; repeat the tests before converting the PR from draft to ready. No automated cross-platform regression suite is claimed.

## 4. Build

Windows x64, MSVC 2019, Qt 5.15.2 (existing codec-enabled build for MP4), CMake 3.31.8 fallback, Oniguruma 6.9.10. On the patched branch run `contrib/win64/build-patched-qqsp.ps1 -Root F:\qsbuild -Source <checkout> -ExistingRuntime <clean runtime directory>`. The original V3 script in the release artifacts targets the **unpatched** base commit, not the patched branch. It temporarily modifies files and restores them after compilation. The permanent builder does not modify the source tree. No QtWebEngine build is performed by either script. The separate original Qt compilation script and exact source/configuration must be supplied by the contributor for fully reproducible codec-enabled builds.

## 5. Redistribution and security

Preserve QQSP/QSP copyright and license files; include Oniguruma license and exact corresponding source. Review obligations for statically linked QSP and dynamically linked Qt/QtWebEngine, Chromium and FFmpeg components, and any MSVC redistributables. Provide corresponding sources, modifications, build scripts and relinking materials as applicable; verify proprietary codec distribution rights separately. Do not treat Git LFS as a license exemption. Qt 5.15.2 contains an old Chromium engine; do not treat this build as suitable for untrusted games or websites. Do not publish private games, logs, credentials or user settings.

References: https://github.com/Sonnix1/Qqsp ; https://gitlab.com/Sonnix1/Qqsp ; https://github.com/kkos/oniguruma/tree/v6.9.10 ; https://doc.qt.io/qt-6/qtwebengine-features.html
