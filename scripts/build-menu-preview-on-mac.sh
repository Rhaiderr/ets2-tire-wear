#!/usr/bin/env bash
# Cross-builds tools/menupreview/menu_preview.exe (Windows x64) with the Brake Fade frontend.
# Run it on Windows (renders with D3D11, WARP if there is no GPU session); it writes PNGs.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
root=$PWD
export PATH="$(brew --prefix llvm)/bin:$(brew --prefix lld)/bin:$PATH"
sdk="../Brake Fade/build/windows-sdk"
ui="$(cd "${SHARED_MOD_UI_DIR:-../Brake Fade}" && pwd)"
imgui="$ui/third_party/imgui"
out=build/menu-preview
mkdir -p "$out/obj"
(cd "$ui" && llvm-rc /fo "$root/$out/ui.res" src/resources.rc)
winsdk=(-imsvc "$sdk/crt/include" -imsvc "$sdk/sdk/include/ucrt" -imsvc "$sdk/sdk/include/shared"
        -imsvc "$sdk/sdk/include/um" -imsvc "$sdk/sdk/include/winrt")
srcs=(tools/menupreview/menu_preview.cpp "$ui/src/"{shared_ui,shared_host,menu_draw,panel_surface,notice_draw,localization,i18n,hub_catalog,hub_state}.cpp
      "$imgui/"{imgui,imgui_draw,imgui_tables,imgui_widgets}.cpp "$imgui/backends/imgui_impl_dx11.cpp")
tp=(); for f in "${srcs[@]}"; do tp+=("/Tp$f"); done
clang-cl --target=x86_64-pc-windows-msvc -fuse-ld=lld -msse4.1 /nologo /utf-8 /MT /O2 /W3 /std:c++17 /EHsc \
    /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE "${winsdk[@]}" \
    /I src /I "$ui/src" /I "$imgui" "${tp[@]}" "$out/ui.res" "/Fo$out/obj/" "/Fe$out/menu_preview.exe" \
    /link /machine:x64 "/libpath:$sdk/crt/lib/x64" "/libpath:$sdk/sdk/lib/um/x64" "/libpath:$sdk/sdk/lib/ucrt/x64" \
    kernel32.lib user32.lib gdi32.lib shell32.lib ole32.lib oleaut32.lib uuid.lib advapi32.lib \
    d3d11.lib dxgi.lib d3dcompiler.lib dinput8.lib windowscodecs.lib
ls -l "$out/menu_preview.exe"
