cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(infinityblade_vita C ASM)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "Infinity Blade")
set(VITA_TITLEID "INBL00001")
set(VITA_VERSION "01.02")
# the version the auto-updater compares (src/config.h) must be the same one: 1.0 is 01.00, 1.0.1 is 01.01
file(STRINGS ${CMAKE_SOURCE_DIR}/src/config.h PORT_VERSION REGEX "define PORT_VERSION")
string(REGEX REPLACE ".*\"([0-9])[.]([0-9])[.]?([0-9]?)\".*" "0\\1.\\2\\3" PORT_VERSION "${PORT_VERSION}")
if(PORT_VERSION MATCHES "^[0-9]+[.][0-9]$")
  set(PORT_VERSION "${PORT_VERSION}0")
endif()
if(NOT PORT_VERSION STREQUAL VITA_VERSION)
  message(FATAL_ERROR "PORT_VERSION in src/config.h makes ${PORT_VERSION}, VITA_VERSION here is ${VITA_VERSION}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/config.h)
# extended memory mode, as the so-loader ports use
set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE2=12 -s CONTENT_ID=EP9000-INBL00001_00-0000000000000000")

# the iOS loader: ~/Projects/iOSLoader next to this folder
set(IOSLOADER_DIR "${CMAKE_SOURCE_DIR}/../iOSLoader" CACHE PATH "the iOSLoader folder")
add_subdirectory(${IOSLOADER_DIR} iosloader)

add_executable(infinityblade.elf src/main.c src/controls.c src/achievements.c src/menus.c src/touch.c src/ue3.c src/render_thread.c src/startup.c
  src/updater.c src/update_util.c)
target_compile_options(infinityblade.elf PRIVATE -std=gnu17 -Wall -O2)
# --wrap: the intro video's sound goes through startup.c, which fades it out
target_link_options(infinityblade.elf PRIVATE -Wl,-q -Wl,--wrap=ios_movie_mix)
target_link_libraries(infinityblade.elf iosloader
  # auto-updater (updater.c): network, HTTPS, the package installer
  SceNet_stub SceNetCtl_stub SceHttp_stub SceSsl_stub ScePromoterUtil_stub)

# The update helper (src/updater_helper.c): a tiny second app the game installs and starts to install an update (an app
# cannot install a new version of itself while it runs). Built like VitaShell's updater app; in the VPK as updater/.
add_executable(ib_update_helper.elf src/updater_helper.c)
target_compile_options(ib_update_helper.elf PRIVATE -std=gnu17 -Wall -O2)
target_link_options(ib_update_helper.elf PRIVATE -Wl,-q)
target_link_libraries(ib_update_helper.elf
  SceAppMgr_stub SceSysmodule_stub ScePromoterUtil_stub SceProcessmgr_stub
  SceIofilemgr_stub SceLibKernel_stub SceKernelThreadMgr_stub SceSysmem_stub SceRtc_stub)
find_program(IB_ELF_CREATE vita-elf-create HINTS "$ENV{VITASDK}/bin")
find_program(IB_MAKE_FSELF vita-make-fself HINTS "$ENV{VITASDK}/bin")
find_program(IB_MKSFOEX vita-mksfoex HINTS "$ENV{VITASDK}/bin")
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/updater_eboot.bin
  COMMAND ${IB_ELF_CREATE} $<TARGET_FILE:ib_update_helper.elf> ${CMAKE_BINARY_DIR}/ib_update_helper.velf
  COMMAND ${IB_MAKE_FSELF} ${CMAKE_BINARY_DIR}/ib_update_helper.velf ${CMAKE_BINARY_DIR}/updater_eboot.bin
  # the same program once more, with the game's own permissions: it takes the game's place before the update (updater.c)
  COMMAND ${IB_MAKE_FSELF} -a 0x2808000000000000 ${CMAKE_BINARY_DIR}/ib_update_helper.velf ${CMAKE_BINARY_DIR}/update.self
  BYPRODUCTS ${CMAKE_BINARY_DIR}/update.self
  DEPENDS ib_update_helper.elf ${CMAKE_SOURCE_DIR}/CMakeLists.txt)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/updater_param.sfo
  COMMAND ${IB_MKSFOEX} -s TITLE_ID=IBUPDATER -s CONTENT_ID=EP9000-IBUPDATER_00-0000000000000000 -s APP_VER=01.00 "Infinity Blade Updater" ${CMAKE_BINARY_DIR}/updater_param.sfo
  DEPENDS ${CMAKE_SOURCE_DIR}/CMakeLists.txt)
add_custom_target(ib_update_helper ALL DEPENDS ${CMAKE_BINARY_DIR}/updater_eboot.bin ${CMAKE_BINARY_DIR}/updater_param.sfo)
add_dependencies(infinityblade.elf ib_update_helper)

# the game runs with the same permissions as VitaShell (0x2808000000000000): needed to use the Vita's package installer
set(VITA_MAKE_FSELF_FLAGS "${VITA_MAKE_FSELF_FLAGS} -a 0x2808000000000000")

vita_create_self(eboot.bin infinityblade.elf UNSAFE)
# The LiveArea: the game's logo and Epic's tower shot as the background, the
# game's own play button (Start.png from the IPA) as the start item, in
# game_art/livearea/; without it the build uses the system's plain LiveArea.
set(LA ${CMAKE_SOURCE_DIR}/game_art/livearea)
if(EXISTS ${LA}/template.xml)
  set(LIVEAREA
    FILE ${LA}/bg.png sce_sys/livearea/contents/bg.png
    FILE ${LA}/startgame.png sce_sys/livearea/contents/startgame.png
    FILE ${LA}/template.xml sce_sys/livearea/contents/template.xml)
  message(STATUS "LiveArea: game_art/livearea")
endif()
# The bubble: the App Store icon kept whole inside a circle, the rest filled with
# its own background carried on (tools/make_icon.py), in game_art/icon/.
set(ICON0 ${CMAKE_SOURCE_DIR}/game_art/icon/icon0.png)
if(EXISTS ${ICON0})
  list(APPEND LIVEAREA FILE ${ICON0} sce_sys/icon0.png)
  message(STATUS "Bubble: game_art/icon/icon0.png")
endif()
# Trophies (src/achievements.c): the game's 60 offline achievements as a trophy pack, made by tools/make_trophies.py
# from its own Game Center pictures. Every build names the list, so a pack the player puts in the app
# (ux0:app/INBL00001/sce_sys/trophy/INFB00001_00/TROPHY.TRP) works too; ATTRIBUTE 0 shows the LiveArea's trophies.
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE=0 -s NP_COMMUNICATION_ID=INFB00001_00")
set(TROPHIES ${CMAKE_SOURCE_DIR}/game_art/trophies/TROPHY.TRP)
if(EXISTS ${TROPHIES})
  list(APPEND LIVEAREA FILE ${TROPHIES} sce_sys/trophy/INFB00001_00/TROPHY.TRP)
  message(STATUS "Trophies: game_art/trophies/TROPHY.TRP")
endif()
# The LiveArea's manual (the book icon), drawn by private/tools/make_manual.py. Every build has it, the public ones too,
# so the player adds only the game's IPA. Its pages hold the game's own pictures, so they are kept out of the repository:
# a build without them has no book icon.
file(GLOB MANUAL_PAGES ${CMAKE_SOURCE_DIR}/private/extras/manual/*.png)
list(LENGTH MANUAL_PAGES MANUAL_COUNT)
foreach(p ${MANUAL_PAGES})
  get_filename_component(n ${p} NAME)
  list(APPEND LIVEAREA FILE ${p} sce_sys/manual/${n})
endforeach()
message(STATUS "Manual: ${MANUAL_COUNT} pages")

vita_create_vpk(InfinityBlade.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME "${VITA_APP_NAME}"
  FILE ${CMAKE_SOURCE_DIR}/rebase/rebase_1.4.3.bin rebase_1.4.3.bin
  # the credit on the start-up screen, in the game's own menu font (tools/make_credit.py)
  FILE ${CMAKE_SOURCE_DIR}/game_art/credit.png credit.png
  # the START button on the game's title (tools/make_start_button.py)
  FILE ${CMAKE_SOURCE_DIR}/game_art/start.png start.png
  FILE ${CMAKE_BINARY_DIR}/updater_eboot.bin updater/eboot.bin
  FILE ${CMAKE_BINARY_DIR}/update.self update.self
  FILE ${CMAKE_BINARY_DIR}/updater_param.sfo updater/param.sfo
  ${LIVEAREA}
)

# Every firmware homebrew runs on (3.60 to 3.74): what the two programs take from Sony's modules is there on each, read
# from the firmwares' own files. Only where those files are (they are Sony's, and not in the repository)
set(FIRMWARE_TOOLS "$ENV{HOME}/Downloads/vita-firmware/tools" CACHE PATH "the firmware check")
if(EXISTS ${FIRMWARE_TOOLS}/check_firmwares.py)
  add_custom_target(check_firmwares ALL
    COMMAND python3 -B ${FIRMWARE_TOOLS}/check_firmwares.py --project ${CMAKE_SOURCE_DIR}
            --elf ${CMAKE_BINARY_DIR}/infinityblade.elf.velf --elf ${CMAKE_BINARY_DIR}/ib_update_helper.velf --battery
    COMMENT "Checking against every firmware")
  add_dependencies(check_firmwares InfinityBlade.vpk-vpk)
else()
  message(STATUS "No firmware check: ${FIRMWARE_TOOLS} isn't there")
endif()

# make send: the new eboot.bin into the installed app (ux0:app/INBL00001) and
# the VPK into ux0:VPK, over VitaShell's FTP (press SELECT in VitaShell first);
# make log: the log and crash dumps into build/.
# Once: make send_vpk (then install ux0:VPK/InfinityBlade.vpk in VitaShell) and
# make send_ipa (your IPA to ux0:data/InfinityBlade/InfinityBlade.ipa).
# Set the Vita's IP once with: cmake -DVITA_IP=<the IP VitaShell shows> ..
set(VITA_IP "" CACHE STRING "The PS Vita's IP, as VitaShell's FTP screen shows it")
file(GLOB IPA_GUESS "${CMAKE_SOURCE_DIR}/*.ipa")
list(LENGTH IPA_GUESS IPA_COUNT)
if(IPA_COUNT GREATER 0)
  list(GET IPA_GUESS 0 IPA_DEFAULT)
else()
  set(IPA_DEFAULT "")
endif()
set(IPA "${IPA_DEFAULT}" CACHE FILEPATH "Your Infinity Blade 1.4.3 IPA")
if(VITA_IP)
  add_custom_target(send
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target all
    COMMAND curl --fail -sS --connect-timeout 15 -o /dev/null ftp://${VITA_IP}:1337/ux0:/app/${VITA_TITLEID}/sce_sys/ || (echo "Not installed yet. Run make send_vpk, then install ux0:VPK/InfinityBlade.vpk in VitaShell." && false)
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send_file.sh ${VITA_IP} ux0:/app/${VITA_TITLEID} ${CMAKE_BINARY_DIR}/eboot.bin
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send_file.sh ${VITA_IP} ux0:/app/${VITA_TITLEID} ${CMAKE_SOURCE_DIR}/rebase/rebase_1.4.3.bin
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send_file.sh ${VITA_IP} ux0:/app/${VITA_TITLEID} ${CMAKE_SOURCE_DIR}/game_art/credit.png
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send_file.sh ${VITA_IP} ux0:/app/${VITA_TITLEID} ${CMAKE_SOURCE_DIR}/game_art/start.png
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send_file.sh ${VITA_IP} ux0:/VPK ${CMAKE_BINARY_DIR}/InfinityBlade.vpk
    COMMAND ${CMAKE_COMMAND} -E echo "Sent ${VITA_VERSION} to the game and ux0:VPK. Start Infinity Blade on the Vita, no need to install.")
  add_custom_target(send_vpk
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target all
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send_file.sh ${VITA_IP} ux0:/VPK ${CMAKE_BINARY_DIR}/InfinityBlade.vpk
    COMMAND ${CMAKE_COMMAND} -E echo "Sent. Install ux0:VPK/InfinityBlade.vpk in VitaShell.")
  add_custom_target(send_ipa
    COMMAND test -f "${IPA}" || (echo "No IPA: put it in ${CMAKE_SOURCE_DIR}, then run cmake .. again" && false)
    COMMAND curl --fail -sS --ftp-create-dirs -T "${IPA}" ftp://${VITA_IP}:1337/ux0:/data/InfinityBlade/InfinityBlade.ipa
    COMMAND ${CMAKE_COMMAND} -E echo "Sent the IPA.")
  # Only what the loader needs to start the game, as the Android ports do: the
  # game's code and its Info.plist, taken out of your IPA (the IPA stays as it is).
  add_custom_target(send_code
    COMMAND test -f "${IPA}" || (echo "No IPA: put it in ${CMAKE_SOURCE_DIR}, then run cmake .. again" && false)
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${CMAKE_BINARY_DIR}/game_code
    COMMAND unzip -q -o "${IPA}" Payload/SwordGame.app/SwordGame Payload/SwordGame.app/Info.plist -d ${CMAKE_BINARY_DIR}/game_code
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send_file.sh ${VITA_IP} ux0:/data/InfinityBlade/Payload/SwordGame.app ${CMAKE_BINARY_DIR}/game_code/Payload/SwordGame.app/SwordGame
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/send_file.sh ${VITA_IP} ux0:/data/InfinityBlade/Payload/SwordGame.app ${CMAKE_BINARY_DIR}/game_code/Payload/SwordGame.app/Info.plist
    COMMAND ${CMAKE_COMMAND} -E echo "Sent the game code. Start Infinity Blade on the Vita.")
  # the game's own files from the IPA, unchanged (only what the iPhone version
  # reads); resumable: files already on the Vita at the same size are skipped
  add_custom_target(send_data
    COMMAND test -f "${IPA}" || (echo "No IPA: put it in ${CMAKE_SOURCE_DIR}, then run cmake .. again" && false)
    COMMAND python3 -B ${CMAKE_SOURCE_DIR}/tools/send_data.py "${IPA}" ${VITA_IP} ux0:/data/InfinityBlade/Payload/SwordGame.app
    USES_TERMINAL)
  # the same files written straight to the Vita's memory card in the Mac's card
  # reader (much faster); finish with vitaeject
  add_custom_target(send_data_card
    COMMAND test -f "${IPA}" || (echo "No IPA: put it in ${CMAKE_SOURCE_DIR}, then run cmake .. again" && false)
    COMMAND python3 -B ${CMAKE_SOURCE_DIR}/tools/send_data.py "${IPA}" --card ux0:/data/InfinityBlade/Payload/SwordGame.app
    USES_TERMINAL)
  add_custom_target(log
    COMMAND sh ${CMAKE_SOURCE_DIR}/tools/fetch_log.sh ${VITA_IP} ${CMAKE_BINARY_DIR})
endif()
