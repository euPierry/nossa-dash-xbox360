cmake_minimum_required(VERSION 3.25)
project(plugins C)

# cada plugin precisa de um endereço só dele; de 0x92000000 para cima o Forza trava
add_library(fsr-forza OBJECT fsr-forza.c plugin_t4.c)
target_include_directories(fsr-forza PRIVATE "${XSDK_ROOT}/src")
xsdk_add_plugin(fsr-forza BASE 0x91CC0000)

add_library(menu-xbox OBJECT menu-xbox.c)
xsdk_add_plugin(menu-xbox BASE 0x914D0000)

# GPL-3.0 (plugins/voz-ps5/LICENSE); o resto da pasta é MIT
# 0x91D00000 a 0x91E18000 é do AnyLink 5.x, e 0x91F00000 é do DashLaunch
add_library(voz-ps5 OBJECT voz-ps5/voz-ps5.c)
xsdk_add_plugin(voz-ps5 BASE 0x91E80000)

# GPL-3.0 (plugins/voz-bt/LICENSE)
add_library(voz-bt OBJECT voz-bt/voz-bt.c)
xsdk_add_plugin(voz-bt BASE 0x91EA0000)
