cmake_minimum_required(VERSION 3.25)
project(plugins C)

# cada plugin precisa de um endereço só dele; de 0x92000000 para cima o Forza trava
add_library(fsr-forza OBJECT fsr-forza.c plugin_t4.c)
target_include_directories(fsr-forza PRIVATE "${XSDK_ROOT}/src")
xsdk_add_plugin(fsr-forza BASE 0x91CC0000)

add_library(menu-xbox OBJECT menu-xbox.c)
xsdk_add_plugin(menu-xbox BASE 0x914D0000)

# GPL-3.0 (plugins/voz-ps5/LICENSE); o resto da pasta é MIT
add_library(voz-ps5 OBJECT voz-ps5/voz-ps5.c)
xsdk_add_plugin(voz-ps5 BASE 0x91D40000)
