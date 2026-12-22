# CMakeLists.txt — build del cliente Mu Online 0.97k.
#
# Replica mu97k.vcxproj (Win32, toolset v143). Los flags se fijan a mano en vez
# de usar los defaults de CMake para que la linea de comandos de cl/link sea la
# misma que la del .vcxproj. .github/scripts/check_cmake_sources.py verifica en CI que la
# lista de fuentes coincide con los ClCompile/ClInclude del .vcxproj.
#
# Uso:
#   cmake -S . -B build -A Win32
#   cmake --build build --config Release
#
# Salida: bin/Client/main.exe + bin/Client/main.map (igual que el .vcxproj).

cmake_minimum_required(VERSION 3.25)

# CMP0091: el runtime de MSVC se elige con MSVC_RUNTIME_LIBRARY.
# CMP0141: el formato de debug info se elige con MSVC_DEBUG_INFORMATION_FORMAT.
cmake_policy(SET CMP0091 NEW)
cmake_policy(SET CMP0141 NEW)

project(mu97k LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(MuPlatform)
if(MU_PLATFORM_ONLY)
    if(NOT MU_PLATFORM_BACKEND STREQUAL "SDL3")
        message(FATAL_ERROR "MU_PLATFORM_ONLY requiere SDL3")
    endif()
    include(MuSDLDependencies)
    add_subdirectory(src/Platform/SDL3)
    return()
endif()
include(MuCompilerOptions)
include(MuWebGPU)
if(MU_PLATFORM_BACKEND STREQUAL "SDL3")
    include(MuSDLDependencies)
    add_subdirectory(src/Platform/SDL3)
else()
    set(MU_MINIAUDIO_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/lib/miniaudio")
endif()


# ── Fuentes ─────────────────────────────────────────────────────────────
# Copiadas de los <ClCompile> del .vcxproj, en el mismo orden. NO usar glob:
# la lista explícita es la que se compara contra el .vcxproj
# (.github/scripts/check_cmake_sources.py).
set(MU_SOURCES
    src/stdafx.cpp
    src/ClientEntry.cpp
    src/GLFunctions.cpp
    src/Text_Data.cpp
    src/Scene_Dispatch.cpp
    src/Scene_Intro.cpp
    src/Scene_Login.cpp
    src/Scene_Loading.cpp
    src/Scene_CharSelect.cpp
    src/GlyphAtlas.cpp
    src/BufferedDraw.cpp
    src/Skinning.cpp
    src/MeshTopology.cpp
    src/Gfx.cpp
    src/Render/Backend/GL/GfxDevice.cpp
    src/Render/Backend/Dispatch.cpp
    src/ResourceTables.cpp
    src/Render/Backend/GL/Skinning.cpp
    src/Render/Backend/GL/MeshDraw.cpp
    src/Render/Backend/GL/ShadowMap.cpp
    src/ShadowLight.cpp
    src/TerrainDraw.cpp
    src/Render/Backend/GL/TerrainRenderer.cpp
    src/Materials.cpp
    src/Render/Backend/GL/FragmentPipeline.cpp
    src/RenderProfile.cpp
    src/RenderState.cpp
    src/Render/Backend/GL/ProfileQueries.cpp
    src/Render/Backend/GL/BufferedDraw.cpp
    src/WorldEffects.cpp
    src/MaterialVisuals.cpp
    src/LooseWingVisuals.cpp
    src/EquipmentVisuals.cpp
    src/RenderDerivedState.cpp
    src/RenderSnapshots.cpp
    src/RenderInterpolation.cpp
    src/RenderInterpolationMath.cpp
    src/RenderFxSnapshots.cpp
    src/SimulationPreparation.cpp
    src/Game_MainLoop.cpp
    src/HeroVitals.cpp
    src/Player_InputTick.cpp
    src/Render_Frame.cpp
    src/Net_Process.cpp
    src/Config_Load.cpp
    src/UIState.cpp
    src/ClientText.cpp
    src/Window.cpp
    src/Platform/Win32/Win32NativeBridge.cpp
    src/Platform/SDL3/SDLWindow.cpp
    src/Platform/SDL3/SDLInput.cpp
    src/Platform/SDL3/SDLGLContext.cpp
    src/Platform/SDL3/SDLTimer.cpp
    src/Platform/SDL3/SDLFileSystem.cpp
    src/Platform/SDL3/SDLNativeBridge.cpp
    src/Platform/SDL3/SDLAudio.cpp
    src/Platform/SDL3/SDLSocket.cpp
    src/Platform/SDL3/SDLFont.cpp
    src/TextShaper.cpp
    src/Platform/Win32/Win32Audio.cpp
    src/Platform/Win32/Win32Timer.cpp
    src/Platform/Win32/Win32Input.cpp
    src/Platform/Win32/Win32Window.cpp
    src/Platform/Win32/Win32FileSystem.cpp
    src/Platform/Win32/Win32Socket.cpp
    src/Platform/Win32/Win32GLContext.cpp
    src/FontFrontend.cpp
    src/SoundManager.cpp
    src/MapManager.cpp
    src/Platform/Win32/ClientWndProc.cpp
    src/Network.cpp
    src/Reconnect.cpp
    src/Ping.cpp
    src/ServerCharacterStats.cpp
    src/ChaosMixRates.cpp
    src/HealthBar.cpp
    src/Net/Recv/Recv_Account.cpp
    src/Net/Recv/Recv_Character.cpp
    src/Net/Recv/Recv_Chat.cpp
    src/Net/Recv/Recv_Combat.cpp
    src/Net/Recv/Recv_Event.cpp
    src/Net/Recv/Recv_Guild.cpp
    src/Net/Recv/Recv_Item.cpp
    src/Net/Recv/Recv_Party.cpp
    src/Net/Recv/Recv_Quest.cpp
    src/Net/Recv/Recv_Trade.cpp
    src/Net/Recv/Recv_Viewport.cpp
    src/Net/Recv/Recv_World.cpp
    src/Input_WndProc.cpp
    src/UserSettings.cpp
    src/Sound_Queue.cpp
    src/Monster_Data.cpp
    src/Terrain_Utils.cpp
    src/Terrain_RenderTerrain.cpp
    src/MathLib.cpp
    src/Particle.cpp
    src/Particle_Move.cpp
    src/BMD_Anim.cpp
    src/BMD_DrawMesh.cpp
    src/BMD_Collision.cpp
    src/MoveEffect.cpp
    src/MoveEffect_Helpers.cpp
    src/MoveJoint.cpp
    src/BMD_SetupRender.cpp
    src/PathFinder.cpp
    src/Entity_Reset.cpp
    src/Entity_HeadMotion.cpp
    src/GL_State.cpp
    src/Effect_Create.cpp
    src/Effect_Combat.cpp
    src/Joint_Create.cpp
    src/Joint_Render.cpp
    src/Sprite.cpp
    src/Camera.cpp
    src/Camera_Movement.cpp
    src/Entity_Render.cpp
    src/Crypto.cpp
    src/Timer.cpp
    src/FrameLimiter.cpp
    src/Music.cpp
    src/EmoteSound.cpp
    src/Terrain_Tile.cpp
    src/GL_2D.cpp
    src/Effect_Tick.cpp
    src/Terrain_Light.cpp
    src/Terrain_RenderFace.cpp
    src/Terrain_RenderBlocks.cpp
    src/Sound_DS3D.cpp
    src/Net_Connect.cpp
    src/Net_PacketSession.cpp
    src/MuEmu.cpp
    src/PacketFrame.cpp
    src/Net_Events.cpp
    src/HWID.cpp
    src/Entity_Init.cpp
    src/Entity_MoveClient.cpp
    src/Character_Motion.cpp
    src/Entity_Spawn.cpp
    src/Scene_CharPreview.cpp
    src/Scene_Resources.cpp
    src/Scene_MapTick.cpp
    src/Scene_ServerSelect_Input.cpp
    src/Chat.cpp
    src/Chat_Bubbles.cpp
    src/Chat_CommandParser.cpp
    src/ChatListBox.cpp
    src/CharMenu_Build.cpp
    src/HUD_Pass1.cpp
    src/HUD_Pass2.cpp
    src/HUD_Pass3.cpp
    src/HUD_Pass4.cpp
    src/HUD_Pass5.cpp
    src/HUD_Pass6.cpp
    src/UI_StatsPanel.cpp
    src/Misc.cpp
    src/Legacy_Runtime.cpp
    src/EntityName.cpp
    src/Entity_Lookup.cpp
    src/Net_Disconnect.cpp
    src/Render_MatrixStack.cpp
    src/Scene_ObjectTick.cpp
    src/Particle_Legacy.cpp
    src/Camera_Login.cpp
    src/Chat_Log.cpp
    src/EmojiPicker.cpp
    src/EmoteMenu.cpp
    src/Terrain_RayCollision.cpp
    src/Platform/Win32/MiniDump.cpp
    src/Combat_AttackEffect.cpp
    src/Runtime_Small.cpp
    src/Runtime_Medium.cpp
    src/Quest_Legacy.cpp
    src/System_Legacy.cpp
    src/GameGuard_Packet.cpp
    src/SMD_Legacy.cpp
    src/UI_LegacyWidgets.cpp
    src/Net_LegacyRuntime.cpp
    src/Scene_CharSelect_Nav.cpp
    src/Item_LegacyHelpers.cpp
    src/UI_DialogInterface.cpp
    src/Item_Durability.cpp
    src/Item_ServerValue.cpp
    src/BMD_LegacyDraw.cpp
    src/Config_TokenParser.cpp
    src/Entity_BoneEffects.cpp
    src/Runtime_Linker.cpp
    src/GameGuard_LegacyHealth.cpp
    src/Item_LegacyLinker.cpp
    src/MathLib_Transforms.cpp
    src/Render_LegacyLinker.cpp
    src/Scene_LegacyCleanup.cpp
    src/Scene_ObjectLegacy.cpp
    src/Terrain_LegacyRender.cpp
    src/UI_LegacyText.cpp
    src/BMD_FilterData.cpp
    src/Quest_UIState.cpp
    src/Cloth_Simulation.cpp
    src/BMD_LegacyEffects.cpp
    src/Scene_LegacyHelpers.cpp
    src/Path_Legacy.cpp
    src/Runtime_Externs.cpp
    src/UI_LegacyExterns.cpp
    src/Entity_ActionLegacy.cpp
    src/Render_LegacyRotatedRect.cpp
    src/UI_GuildLegacy.cpp
    src/String_ResourceLegacy.cpp
    src/Entity_LegacyEffects.cpp
    src/Combat_LegacyAnimation.cpp
    src/Render_LegacyTransforms.cpp
    src/Render_LegacyBillboards.cpp
    src/UI_LegacyWidgetSystem.cpp
    src/Render_LegacyTrails.cpp
    src/UI_LegacyGameHelpers.cpp
    src/Net_LegacyAuth.cpp
    src/Terrain_LegacyLoad.cpp
    src/Path_LegacyReset.cpp
    src/Font_LegacyFactory.cpp
    src/SMD_Parser.cpp
    src/CharacterEffects.cpp
    src/CharacterCloth.cpp
    src/ClothPresentation.cpp
    src/ObjectPose.cpp
    src/Entity_AnimationLegacy.cpp
    src/Combat_LegacyAttackEffects.cpp
    src/Entity_LegacyPoolCleanup.cpp
    src/Item_LegacyGridInsert.cpp
    src/Item_TypeLegacy.cpp
    src/Entity_LegacyTeleport.cpp
    src/Skills_WarriorLegacy.cpp
    src/Render_LegacyDamageNumbers.cpp
    src/GL_LegacyState.cpp
    src/MathLib_Angle.cpp
    src/BMD_LegacyLoading.cpp
    src/Cursor_Render.cpp
    src/Input_Timing.cpp
    src/Process_Exit.cpp
    src/Net_Bux.cpp
    src/Scene_EntityLifecycle.cpp
    src/Scene_OpenWorld.cpp
    src/Scene_AssetLoad.cpp
    src/Camera_Unproject.cpp
    src/Net/Protocol/Protocol_Check.cpp
    src/GameGuard_InitTrampoline.cpp
    src/Render_WorldHelpers.cpp
    src/BMD_Load.cpp
    src/globals.cpp
    src/Model_Items.cpp
    src/Model_CustomAnim.cpp
    src/Model_Monsters.cpp
    src/Model_Players.cpp
    src/Model_Effects.cpp
    src/Model_Misc.cpp
    src/Model_SkillEffects.cpp
    src/Model_Gates.cpp
    src/Combat.cpp
    src/Combat_AttackStage.cpp
    src/Combat_Projectiles.cpp
    src/Combat_Targeting.cpp
    src/Skills.cpp
    src/Skills_WizardElf.cpp
    src/Game_CharSelectTick.cpp
    src/Game_EnterWorldTick.cpp
    src/Game_SceneUpdate.cpp
    src/Movement.cpp
    src/CheckGate.cpp
    src/Input.cpp
    src/Mouse_Hover.cpp
    src/Item_Equip.cpp
    src/Item_EquipSlots.cpp
    src/Item_Move.cpp
    src/Item_Display.cpp
    src/Item_SpecialOption.cpp
    src/Item_Data.cpp
    src/Item_Inventory.cpp
    src/Item_EquipmentQueries.cpp
    src/Item_EquipmentAutoSwap.cpp
    src/Item_InventoryGrid.cpp
    src/Item_InventoryRender.cpp
    src/Item_ChaosMix.cpp
    src/Item_ClickHandler.cpp
    src/RightClickMove.cpp
    src/ContentCatalog.cpp
    src/Skill_Data.cpp
    src/Gate_Data.cpp
    src/Filter_Data.cpp
    src/Dialog_Data.cpp
    src/Quest_Data.cpp
    src/NPC_Data.cpp
    src/NPC_ModelLoad.cpp
    src/Font_Layout.cpp
    src/Monster.cpp
    src/SecondPassword.cpp
    src/Party.cpp
    src/Party_NameMatch.cpp
    src/Ambient_Particles.cpp
    src/Entity_DrawByType.cpp
    src/Entity_DrawAt.cpp
    src/Entity_DrawSetup.cpp
    src/Entity_PrepareRender.cpp
    src/Entity_Render_3D.cpp
    src/Entity_RenderAll_3D.cpp
    src/Entity_UpdateRender.cpp
    src/Render_PlayerEquipment.cpp
    src/HUD_Render.cpp
    src/ItemDrop_Render.cpp
    src/ItemDrop_Render2.cpp
    src/Particle_Draw.cpp
    src/Particle_Render.cpp
    src/Particle_Spawn.cpp
    src/Player_Render.cpp
    src/RenderLinkObject.cpp
    src/SkillEffect_Render.cpp
    src/Sprite_Draw.cpp
    src/Render_SpriteHelpers.cpp
    src/Terrain_Render.cpp
    src/Terrain_Water.cpp
    src/Render/Texture/ImageCodec.cpp
    src/TextCore.cpp
    src/TextAtlas.cpp
    src/UniBreak.c
    src/Utf8Proc.c
    src/Render/Texture/Texture.cpp
    src/Trail_Render.cpp
    src/Weather.cpp
    src/Weather_Particles.cpp
    src/Scene_Login_ServerSelect.cpp
    src/Sound.cpp
    src/Terrain.cpp
    src/Trade.cpp
    src/UI_InGameMenu.cpp
    src/UI_PanelInput.cpp
    src/UI_IME.cpp
    src/UI_TextBitmap.cpp
    src/UI_Tooltip.cpp
    src/Chat_Gestures.cpp
    src/GoldenArcher.cpp
    src/EventTimer.cpp
    src/BuffBar.cpp
    src/ChatHistory.cpp
    src/DataPrefetch.cpp
    src/MiniMap.cpp
    src/Camera3D.cpp
    src/OptionsMenu.cpp
    src/MoveList.cpp
    src/Chat_InputTick.cpp
    src/Chat_Send.cpp
    src/UI_SkillHotkeys.cpp
    src/UI_GuildMark.cpp
    src/RenderItemInfo.cpp
    src/Scene_Objects.cpp
    src/Scene_ObjectInteraction.cpp
    src/Scene_ObjectUpdate.cpp
    src/BMD_SkinUpdate.cpp
    src/Benchmark.cpp
)

# <ClInclude> del .vcxproj: sólo para que aparezcan en el IDE.
set(MU_HEADERS
    src/IClientSettings.h
    src/ClientSettings.h
    src/IDiagnostics.h
    src/Diagnostics.h
    src/Platform/Win32/Win32Diagnostics.h
    src/Platform/Posix/PosixDiagnostics.h
    src/IIdentity.h
    src/Identity.h
    src/Platform/Win32/Win32Identity.h
    src/Platform/Posix/PosixIdentity.h
    src/LocalTime.h
    src/Text.h
    src/GuardedOperation.h
    src/ObjectRegistry.h
    src/SceneObjectCell.h
    src/PlatformHeaders.h
    src/DebugHeaders.h
    src/Platform/Posix/WinTypes.h
    src/stdafx.h
    src/functions.h
    src/globals.h
    src/structs.h
    src/ghidra_compat.h
    src/types.h
    src/Config.h
    src/ServerConfig.h
    src/UserSettings.h
    src/UIState.h
    src/ChatTypes.h
    src/EntityView.h
    src/EntityName.h
    src/WorldEffects.h
    src/MaterialVisuals.h
    src/LooseWingVisuals.h
    src/EquipmentVisuals.h
    src/FramePointerSet.h
    src/RenderDerivedState.h
    src/RenderSnapshots.h
    src/RenderInterpolation.h
    src/RenderInterpolationMath.h
    src/RenderFxSnapshots.h
    src/SimulationPreparation.h
    src/CharacterEffects.h
    src/CharacterCloth.h
    src/ClothPresentation.h
    src/ClothTypes.h
    src/ObjectPose.h
    src/ObjectBounds.h
    src/EntityTypes.h
    src/PathContext.h
    src/ModelTypes.h
    src/SmdImport.h
    src/ResourceLimits.h
    src/BMDFileTypes.h
    src/CharacterAttributeView.h
    src/ClientText.h
    src/RightClickMove.h
    src/ContentCatalog.h
    src/ItemDefines.h
    src/Item_ServerValue.h
    src/GoldenArcher.h
    src/Window.h
    src/CompilerCompat.h
    src/NativeBridge.h
    src/Platform/SDL3/SDLPlatform.h
    src/IAudio.h
    src/ITimer.h
    src/IInput.h
    src/IWindow.h
    src/Platform/Win32/Win32Window.h
    src/IFileSystem.h
    src/ISocket.h
    src/Platform/SDL3/SDLFont.h
    src/GlyphAtlas.h
    src/Gfx.h
    src/ResourceTables.h
    src/Skinning.h
    src/MeshDraw.h
    src/TerrainDraw.h
    src/BMDDevice.h
    src/Materials.h
    src/RenderBackend.h
    src/Render/Backend/Api.h
    src/Render/Backend/GfxDevice.h
    src/MeshTopology.h
    src/Render/Backend/GL/FragmentPipeline.h
    src/Render/Backend/GL/TerrainRenderer.h
    src/RenderProfile.h
    src/RenderState.h
    src/ProfileStats.h
    src/Render/Backend/GL/ProfileUploads.h
    src/Render/Backend/GL/ProfileQueries.h
    src/BufferedDraw.h
    src/TransformMath.h
    src/TransformWorkers.h
    src/IGLContext.h
    src/GLFunctions.h
    src/Platform/GL/glad.h
    src/Platform/Win32/Win32GLContext.h
    src/Font.h
    src/PanelAnchor.h
    src/EventTimer.h
    src/BuffBar.h
    src/ChatHistory.h
    src/DataPrefetch.h
    src/MiniMap.h
    src/Camera3D.h
    src/OptionsMenu.h
    src/MoveList.h
    src/SoundManager.h
    src/MapManager.h
    src/HeroVitals.h
    src/Network.h
    src/Reconnect.h
    src/Ping.h
    src/ServerCharacterStats.h
    src/ChaosMixRates.h
    src/HealthBar.h
    src/Net/Recv/NetRecv.h
    src/Combat.h
    src/Skills.h
    src/Game_CharSelectTick.h
    src/Game_EnterWorldTick.h
    src/Game_MainLoop.h
    src/FrameLimiter.h
    src/Game_SceneUpdate.h
    src/Movement.h
    src/Input.h
    src/Item_Equip.h
    src/Monster.h
    src/Net.h
    src/HWID.h
    src/PacketFrame.h
    src/SecondPassword.h
    src/Party.h
    src/Camera.h
    src/Entity_DrawAt.h
    src/Entity_PrepareRender.h
    src/Entity_Render.h
    src/DamagePointTypes.h
    src/ItemTypes.h
    src/JointTypes.h
    src/Entity_Render_3D.h
    src/Entity_RenderAll_3D.h
    src/HUD_Render.h
    src/ItemDrop_Render.h
    src/Particle_Draw.h
    src/Particle_Render.h
    src/Player_Render.h
    src/Render.h
    src/SkillEffect_Render.h
    src/Sprite_Draw.h
    src/Terrain_Render.h
    src/Render/Texture/ImageCodec.h
    src/TextCore.h
    src/NetText.h
    src/TextShaper.h
    src/TextAtlas.h
    src/Render/Texture/Texture.h
    src/Scene.h
    src/Scene_CharSelect.h
    src/Scene_Dispatch.h
    src/Scene_Intro.h
    src/Scene_Loading.h
    src/Scene_Login.h
    src/Scene_Login_ServerSelect.h
    src/Sound.h
    src/Terrain.h
    src/Trade.h
    src/UI.h
    src/GameEnums.h
    src/MiniDump.h
    src/Benchmark.h
    src/resource.h
    src/Net/Protocol/ProtocolBase.h
    src/Net/Protocol/GameServerProtocol.h
    src/Net/Protocol/ConnectServerProtocol.h
)

set(MU_RESOURCES
    src/resource.rc
)

# El .rc va en una librería OBJECT aparte: el generador de Visual Studio copia
# los defines de C++ al ResourceCompile del mismo target, y el .vcxproj no le
# pasa ningún define a rc.exe. El .res resultante se enlaza igual en main.exe.
if(WIN32)
add_library(mu97k_res OBJECT ${MU_RESOURCES})
set_target_properties(mu97k_res PROPERTIES FOLDER lib)
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/src" PREFIX "src" FILES ${MU_RESOURCES})

endif()

# Las listas anteriores son el inventario común. Cada build enlaza un solo backend.
list(FILTER MU_SOURCES EXCLUDE REGEX "src/Platform/SDL3/")
# El shaping (HarfBuzz/SheenBidi) vive en la biblioteca de plataforma SDL3.
list(REMOVE_ITEM MU_SOURCES src/TextShaper.cpp)
if(NOT WIN32)
    list(FILTER MU_SOURCES EXCLUDE REGEX "src/Platform/Win32/")
endif()
if(MU_PLATFORM_BACKEND STREQUAL "SDL3")
    list(FILTER MU_SOURCES EXCLUDE REGEX "src/Platform/Win32/Win32(Window|Input|GLContext|Timer|FileSystem|NativeBridge|Audio|Socket)\\.cpp$")
endif()
if(WIN32)
    add_executable(mu97k WIN32 ${MU_SOURCES} ${MU_HEADERS} $<TARGET_OBJECTS:mu97k_res>)
else()
    add_executable(mu97k ${MU_SOURCES} ${MU_HEADERS})
endif()

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}/src" PREFIX "src"
    FILES ${MU_SOURCES} ${MU_HEADERS})

set_target_properties(mu97k PROPERTIES
    OUTPUT_NAME main
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
    # Igual que el .vcxproj: se enlaza directo sobre bin/Client/, donde están
    # Data/ y Config.ini.
    RUNTIME_OUTPUT_DIRECTORY_DEBUG   "${CMAKE_CURRENT_SOURCE_DIR}/bin/Client"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}/bin/Client"
    PDB_OUTPUT_DIRECTORY_DEBUG       "${CMAKE_CURRENT_SOURCE_DIR}/bin/Client"
    PDB_OUTPUT_DIRECTORY_RELEASE     "${CMAKE_CURRENT_SOURCE_DIR}/bin/Client"
    VS_DEBUGGER_WORKING_DIRECTORY    "${CMAKE_CURRENT_SOURCE_DIR}/bin/Client"
)

target_include_directories(mu97k PRIVATE
    src
    ${MU_MINIAUDIO_INCLUDE_DIR}
)

# Modo benchmark (src/Benchmark.h): siempre en Debug; en Release sólo si
# se configura con -DMU_BENCHMARK=ON.  Las Releases publicadas no lo traen.
option(MU_BENCHMARK "Incluir el modo benchmark tambien en Release" OFF)

if(MSVC)
# CharacterSet=MultiByte -> _MBCS. NO se define UNICODE/_UNICODE.
# Van como opciones /D y no con target_compile_definitions porque el
# generador de Visual Studio ignora $<COMPILE_LANGUAGE> en las definiciones y
# se las pasaría también a rc.exe; el .vcxproj no le pasa defines al .rc.
set(MU_DEFINES
    /DWIN32
    $<$<CONFIG:Debug>:/D_DEBUG>
    $<$<CONFIG:Release>:/DNDEBUG>
    /D_WINDOWS
    /D_CRT_SECURE_NO_WARNINGS
    /D_CRT_NONSTDC_NO_WARNINGS
    /D_WINSOCK_DEPRECATED_NO_WARNINGS
    /D_MBCS
)
target_compile_options(mu97k PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:${MU_DEFINES}>"
)

# Modo benchmark: ver la opcion MU_BENCHMARK arriba.
target_compile_options(mu97k PRIVATE
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<OR:$<BOOL:${MU_BENCHMARK}>,$<CONFIG:Debug>>>:/DMU_BENCHMARK>")

# BasicRuntimeChecks=Default y SDLCheck=false en Debug: sin /RTC, con /sdl-.
target_compile_options(mu97k PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:/W3>"
    "$<$<COMPILE_LANGUAGE:CXX>:${MU_COMMON_COMPILE_OPTIONS}>"
    "$<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Debug>>:/sdl->"
)

# PCH: stdafx.cpp lo crea (/Yc), el resto lo usa (/Yu). No se usa
# target_precompile_headers porque ése fuerza un /FI propio; el .vcxproj
# depende de que cada .cpp haga #include "stdafx.h".
set(MU_PCH_USERS ${MU_SOURCES})
list(REMOVE_ITEM MU_PCH_USERS src/Render/Backend/GL/FragmentPipeline.cpp src/Gfx.cpp src/Render/Backend/GL/GfxDevice.cpp src/Render/Backend/Dispatch.cpp src/RenderState.cpp src/TerrainDraw.cpp src/Render/Backend/GL/TerrainRenderer.cpp src/RenderProfile.cpp src/Render/Backend/GL/ProfileQueries.cpp src/stdafx.cpp src/Render/Texture/ImageCodec.cpp src/TextCore.cpp src/Utf8Proc.c src/UniBreak.c src/GLFunctions.cpp src/Render/Backend/GL/BufferedDraw.cpp src/GlyphAtlas.cpp src/BufferedDraw.cpp src/Skinning.cpp src/MeshTopology.cpp src/Render/Backend/GL/MeshDraw.cpp src/Render/Backend/GL/Skinning.cpp src/ResourceTables.cpp src/Render/Backend/GL/ShadowMap.cpp src/ShadowLight.cpp)
set_source_files_properties(${MU_PCH_USERS} PROPERTIES
    COMPILE_OPTIONS "/Yustdafx.h")
# La sonda gráfica compila el backend real sin depender del PCH del ejecutable.
set_source_files_properties(src/Materials.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<STREQUAL:$<TARGET_PROPERTY:NAME>,mu97k>:/Yustdafx.h>")
set_source_files_properties(src/stdafx.cpp PROPERTIES
    COMPILE_OPTIONS "/Ycstdafx.h")

else()
    target_compile_options(mu97k PRIVATE ${MU_COMMON_COMPILE_OPTIONS})
    target_compile_definitions(mu97k PRIVATE $<$<CONFIG:Debug>:_DEBUG>
        $<$<OR:$<BOOL:${MU_BENCHMARK}>,$<CONFIG:Debug>>:MU_BENCHMARK>)
    if(MINGW)
        # Los mismos defines que MSVC. Con -std=c++17 (sin extensiones) GCC
        # define _WIN32 pero no WIN32.
        target_compile_definitions(mu97k PRIVATE WIN32 _WINDOWS _MBCS
            _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
    endif()
    # Mantener los artefactos Linux separados del cliente Windows de prueba.
    set_target_properties(mu97k PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_BINARY_DIR}/bin"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_BINARY_DIR}/bin")
endif()

if(MU_PLATFORM_BACKEND STREQUAL "SDL3")
    target_link_libraries(mu97k PRIVATE mu_platform_sdl)
    target_compile_definitions(mu97k PRIVATE MU_MINIAUDIO_LINKED MU_SDL_FONTS)
endif()

if(WIN32)
target_link_libraries(mu97k PRIVATE
    opengl32
    winmm
    ws2_32
    version
    dxguid
    dsound
    imm32
)

# Linker:
#   Debug:   /INCREMENTAL, /DYNAMICBASE:NO + /FIXED (sin ASLR, para leer DAT_ en
#            sus VAs originales), /MAP + /MAPINFO:EXPORTS.
#   Release: /INCREMENTAL:NO, /OPT:REF, /OPT:ICF, /LTCG. El .vcxproj NO genera
#            .map en Release; acá sí se pide (/MAP) para poder comparar símbolos.
#            /MAP no cambia el contenido del exe.
if(MINGW)
    # Todo estático (libstdc++, libgcc y winpthreads): el exe no pide las DLL
    # del toolchain. El .map sirve para resolver stacks de crash.
    target_link_options(mu97k PRIVATE -static "-Wl,-Map,$<TARGET_FILE_DIR:mu97k>/main.map")
    # GCC ignora los #pragma comment(lib): la que MSVC toma de ahí va acá.
    target_link_libraries(mu97k PRIVATE rpcrt4)
else()
target_link_options(mu97k PRIVATE
    /DEBUG
    /MAP:$<TARGET_FILE_DIR:mu97k>/main.map
    $<$<CONFIG:Debug>:/INCREMENTAL>
    $<$<CONFIG:Debug>:/DYNAMICBASE:NO>
    $<$<CONFIG:Debug>:/FIXED>
    $<$<CONFIG:Debug>:/MAPINFO:EXPORTS>
    $<$<CONFIG:Release>:/INCREMENTAL:NO>
    $<$<CONFIG:Release>:/OPT:REF>
    $<$<CONFIG:Release>:/OPT:ICF>
    $<$<CONFIG:Release>:/LTCG>
)
endif()

else()
    find_package(OpenGL REQUIRED)
    target_link_libraries(mu97k PRIVATE OpenGL::GL)
    target_link_options(mu97k PRIVATE "-Wl,-Map,$<TARGET_FILE_DIR:mu97k>/main.map")
endif()

set_property(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT mu97k)

# DESVIACION: prueba de crecimiento real sin contexto GL, en ambos sistemas.
find_package(Threads REQUIRED)
target_link_libraries(mu97k PRIVATE Threads::Threads)
if(MU_RENDER_WEBGPU)
    target_sources(mu97k PRIVATE
        src/Render/Backend/WebGPU/Device.cpp src/Render/Backend/WebGPU/Renderer.cpp
        src/Render/Backend/WebGPU/MeshDraw.cpp
        src/Render/Backend/WebGPU/Stubs.cpp src/Render/Backend/WebGPU/Device.h
        src/Render/Backend/WebGPU/Renderer.h)
    target_link_libraries(mu97k PRIVATE dawn::webgpu_dawn)
    target_compile_definitions(mu97k PRIVATE MU_RENDER_WEBGPU)
endif()
enable_testing()
add_executable(mu_resource_tables_test EXCLUDE_FROM_ALL
    tests/ResourceTables.cpp src/ResourceTables.cpp)
target_include_directories(mu_resource_tables_test PRIVATE src)
target_compile_features(mu_resource_tables_test PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(mu_resource_tables_test PRIVATE /EHsc)
endif()
add_test(NAME resource_tables COMMAND mu_resource_tables_test)

add_executable(mu_frame_pointer_set_test EXCLUDE_FROM_ALL tests/FramePointerSet.cpp)
target_include_directories(mu_frame_pointer_set_test PRIVATE src)
target_compile_features(mu_frame_pointer_set_test PRIVATE cxx_std_17)
add_test(NAME frame_pointer_set COMMAND mu_frame_pointer_set_test)

add_executable(mu_text_core_test EXCLUDE_FROM_ALL tests/TextCore.cpp src/TextCore.cpp src/Utf8Proc.c src/UniBreak.c)
target_include_directories(mu_text_core_test PRIVATE src)
target_compile_features(mu_text_core_test PRIVATE cxx_std_17)
if(MSVC)
    # Sin /utf-8 MSVC codifica dos veces los \u de los literales u8.
    target_compile_options(mu_text_core_test PRIVATE /utf-8)
endif()
add_test(NAME text_core COMMAND mu_text_core_test)

add_executable(mu_transform_workers_test EXCLUDE_FROM_ALL tests/TransformWorkers.cpp)
target_include_directories(mu_transform_workers_test PRIVATE src)
target_compile_features(mu_transform_workers_test PRIVATE cxx_std_17)
target_link_libraries(mu_transform_workers_test PRIVATE Threads::Threads)
if(MSVC)
    target_compile_options(mu_transform_workers_test PRIVATE /EHsc /fp:precise)
endif()
add_test(NAME transform_workers COMMAND mu_transform_workers_test)

# DESVIACION: R1 valida percentiles y queries asincronas sin driver/contexto.
add_executable(mu_render_profile_test EXCLUDE_FROM_ALL
    tests/RenderProfile.cpp src/Render/Backend/GL/ProfileQueries.cpp)
target_include_directories(mu_render_profile_test PRIVATE src)
target_compile_features(mu_render_profile_test PRIVATE cxx_std_17)
add_test(NAME render_profile COMMAND mu_render_profile_test)

add_executable(mu_render_profile_flow_test EXCLUDE_FROM_ALL
    tests/RenderProfileFlow.cpp src/RenderProfile.cpp)
target_include_directories(mu_render_profile_flow_test PRIVATE src)
target_compile_features(mu_render_profile_flow_test PRIVATE cxx_std_17)
add_test(NAME render_profile_flow COMMAND mu_render_profile_flow_test)

# DESVIACION R3a: contrato de captura/fallback sin necesitar un driver GL.
add_executable(mu_terrain_draw_flow_test EXCLUDE_FROM_ALL tests/TerrainDrawFlow.cpp src/TerrainDraw.cpp)
target_include_directories(mu_terrain_draw_flow_test PRIVATE src)
target_compile_features(mu_terrain_draw_flow_test PRIVATE cxx_std_17)
add_test(NAME terrain_draw_flow COMMAND mu_terrain_draw_flow_test)

# Verificación gráfica SDL3: obligatoria con Mesa en Linux, omisible si el
# runner Windows no dispone de un contexto 3.3 (salida77, no un falso pase).
if(MU_PLATFORM_BACKEND STREQUAL "SDL3")
    add_executable(mu_bmd_device_test EXCLUDE_FROM_ALL
        tests/BMDDevice.cpp
        src/GLFunctions.cpp src/ResourceTables.cpp
        src/RenderProfile.cpp src/Render/Backend/GL/ProfileQueries.cpp
        src/Materials.cpp src/Render/Backend/GL/FragmentPipeline.cpp src/GlyphAtlas.cpp src/BufferedDraw.cpp src/Skinning.cpp src/MeshTopology.cpp
        src/Render/Backend/GL/BufferedDraw.cpp src/Render/Backend/GL/MeshDraw.cpp
        src/Render/Backend/GL/ShadowMap.cpp src/ShadowLight.cpp
        src/Render/Backend/GL/Skinning.cpp src/Gfx.cpp src/Render/Backend/GL/GfxDevice.cpp
        src/Render/Backend/Dispatch.cpp src/RenderState.cpp)
    target_include_directories(mu_bmd_device_test PRIVATE src ${MU_MINIAUDIO_INCLUDE_DIR})
    target_compile_features(mu_bmd_device_test PRIVATE cxx_std_17)
    target_link_libraries(mu_bmd_device_test PRIVATE SDL3::SDL3-static)
    if(WIN32)
        target_link_libraries(mu_bmd_device_test PRIVATE opengl32)
    else()
        target_link_libraries(mu_bmd_device_test PRIVATE GL)
    endif()
    if(MSVC)
        target_compile_options(mu_bmd_device_test PRIVATE /EHsc /fp:precise /UNDEBUG)
    else()
        target_compile_options(mu_bmd_device_test PRIVATE -UNDEBUG $<$<CONFIG:Release>:-g>)
    endif()
    add_test(NAME bmd_device COMMAND mu_bmd_device_test)

    # Texto Unicode: el layout nuevo tiene que dar el mismo 1252 que antes.
    add_executable(mu_text_shaper_test EXCLUDE_FROM_ALL
        tests/TextShaper.cpp src/TextCore.cpp src/Utf8Proc.c src/UniBreak.c
        src/Render/Texture/ImageCodec.cpp)
    target_include_directories(mu_text_shaper_test PRIVATE src)
    target_compile_features(mu_text_shaper_test PRIVATE cxx_std_17)
    target_compile_definitions(mu_text_shaper_test PRIVATE
        MU_TEST_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/bin/Client/Data/Font")
    target_link_libraries(mu_text_shaper_test PRIVATE mu_platform_sdl)
    if(MSVC)
        target_compile_options(mu_text_shaper_test PRIVATE /utf-8 /EHsc)
    endif()
    add_test(NAME text_shaper COMMAND mu_text_shaper_test)
    set_tests_properties(bmd_device PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 120)
endif()

add_executable(mu_panel_anchor_test EXCLUDE_FROM_ALL tests/PanelAnchor.cpp)
target_include_directories(mu_panel_anchor_test PRIVATE src)
target_compile_features(mu_panel_anchor_test PRIVATE cxx_std_17)
add_test(NAME panel_anchor COMMAND mu_panel_anchor_test)
