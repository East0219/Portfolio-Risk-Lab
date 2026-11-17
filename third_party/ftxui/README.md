# FTXUI 7.0.3

Official release: https://github.com/ArthurSonzogni/FTXUI/releases/tag/v7.0.3
Source: https://github.com/ArthurSonzogni/FTXUI/releases/download/v7.0.3/ftxui-amalgamated.zip
Pinned commit: f921fad. License: MIT (LICENSE included).
The upstream amalgamated ftxui.hpp and ftxui.cpp are included without modifications.
No download or system FTXUI installation is needed during build or execution.

SHA-256:
- ftxui.hpp: 063a53c13e8ab89bbf6f533a4e28f91566279b3744d5b59110fb200f2b3a6049
- ftxui.cpp: 56cde550d3a38c5ce6763b4acafe9e7b548719ed48ec15d71830d3cc2ad3d165
- LICENSE: 0224d97639ad37047d719a5ed5c0acc98de1c58ae63be0c27183dcad1328fc61

GNU build: C++20, -pthread; Windows additionally UNICODE, _UNICODE, NOMINMAX.
MSVC: /std:c++20 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX (vendor /bigobj).
FTXUI is used only in AppTerminal and its UI tests, never in financial algorithms.
External UI library use remains subject to instructor permission.
