# The library (U01), namespace ikizama::gui; the target ikizama::gui adds the controls to it (U20, gui/lib). The public C++
# API is include/ikizama/gui.h (U30); the headers of the implementation stay next to their sources. Platform-specific code only through SDL3 or in platform/.
add_library(gui STATIC)
set_target_properties(gui PROPERTIES OUTPUT_NAME ikizama-gui)
ikizama_gui_target_options(gui)

target_sources(gui PRIVATE
    dependencies.h
    dependencies.cpp
    embedding/app.h
    embedding/app.cpp
    embedding/hostmodel.h
    embedding/hostmodel.cpp
    embedding/itemtype.h
    embedding/itemtype.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../include/ikizama/gui.h
    items/accessibility.h
    items/accessibility.cpp
    items/action.h
    items/action.cpp
    items/anchors.h
    items/anchors.cpp
    items/drag.h
    items/drag.cpp
    items/dragdrop.h
    items/dragdrop.cpp
    items/droparea.h
    items/droparea.cpp
    items/flickable.h
    items/flickable.cpp
    items/gpuitem.h
    items/gpuitem.cpp
    items/imageitem.h
    items/imageitem.cpp
    items/input.h
    items/indexranges.h
    items/indexranges.cpp
    items/inputrouter.h
    items/inputrouter.cpp
    items/item.h
    items/item.cpp
    items/itemgeometry.cpp
    items/itemmodel.h
    items/itemmodel.cpp
    items/itemview.h
    items/itemview.cpp
    items/itemviewdrag.cpp
    items/itemviewinput.cpp
    items/itemviewlayout.cpp
    items/listview.cpp
    items/gridview.cpp
    items/keynames.h
    items/shortcut.h
    items/shortcut.cpp
    items/layeritem.h
    items/layeritem.cpp
    items/layoutproperties.h
    items/layoutproperties.cpp
    items/layouts.h
    items/layouts.cpp
    items/layoutsolver.h
    items/layoutsolver.cpp
    items/mimedata.h
    items/mimedata.cpp
    items/menu.h
    items/menu.cpp
    items/mousearea.h
    items/mousearea.cpp
    items/pathitem.h
    items/pathitem.cpp
    items/popup.h
    items/popup.cpp
    items/positioners.h
    items/positioners.cpp
    items/rectangle.h
    items/rectangle.cpp
    items/rowheights.h
    items/rowheights.cpp
    items/rowarrow.h
    items/scene.h
    items/scene.cpp
    items/signal.h
    items/scenehost.h
    items/tableview.h
    items/tableview.cpp
    items/text.h
    items/text.cpp
    items/textedit.h
    items/textedit.cpp
    items/textedithistory.cpp
    items/texteditinput.cpp
    items/texteditstyles.cpp
    items/treedump.h
    items/treedump.cpp
    module/actions.cpp
    module/animations.cpp
    module/appearance.cpp
    module/classes.h
    module/components.h
    module/components.cpp
    module/data.cpp
    module/dragdrop.cpp
    module/debugrunner.h
    module/desktop.cpp
    module/dialogs.cpp
    module/popups.cpp
    module/debugrunner.cpp
    module/images.cpp
    module/menus.cpp
    module/models.h
    module/models.cpp
    module/natives.h
    module/treemodel.cpp
    module/objectclass.h
    module/itemclass.h
    module/items.cpp
    module/inputitems.cpp
    module/layoutitems.cpp
    module/shapes.cpp
    module/events.cpp
    module/itemviews.h
    module/itemviews.cpp
    module/libraries.h
    module/libraries.cpp
    module/reactions.h
    module/reactive.cpp
    module/reference.h
    module/reference.cpp
    module/scriptlogic.h
    module/hotreload.cpp
    module/scriptlogic.cpp
    module/states.h
    module/states.cpp
    module/frames.cpp
    module/support.h
    module/testing.cpp
    module/textedit.cpp
    module/uimodule.h
    module/uimodule.cpp
    module/windowdata.h
    module/windows.cpp
    module/values.cpp
    module/views.h
    module/views.cpp
    platform/fontfolders.h
    platform/fontfolders.cpp
    platform/menubar.h
    platform/menubar.cpp
    platform/accessibility.h
    platform/accessibility.cpp
    platform/desktop.h
    platform/desktop.cpp
    platform/desktopwindows.cpp
    platform/dragout.h
    platform/dragout.cpp
    platform/dbus.h
    platform/motion.h
    platform/motion.cpp
    platform/preferences.h
    platform/preferences.cpp
    platform/processinfo.h
    platform/processinfo.cpp
    platform/terminal.h
    platform/terminal.cpp
    preview/preview.h
    preview/preview.cpp
    preview/previewobjects.cpp
    preview/previewobjects.h
    preview/previewselection.cpp
    reactive/animation.h
    reactive/animation.cpp
    reactive/easing.h
    reactive/easing.cpp
    reactive/graph.h
    reactive/graph.cpp
    reactive/observable.h
    reactive/property.h
    render/batcher.h
    render/batcher.cpp
    render/color.h
    render/colormath.h
    render/colormath.cpp
    render/geometry.h
    render/glyphatlas.h
    render/glyphatlas.cpp
    render/gpu.h
    render/gpu.cpp
    render/gpusurface.h
    render/gpusurface.cpp
    render/image.h
    render/icons.h
    render/icons.cpp
    render/imagecontent.h
    render/imageloading.h
    render/imageloading.cpp
    render/imagecontent.cpp
    render/imagefile.h
    render/imagefile.cpp
    render/rastercache.h
    render/rastercache.cpp
    render/readback.h
    render/readback.cpp
    render/renderer.h
    render/renderer.cpp
    render/renderlist.h
    render/renderlist.cpp
    render/scenegraph.h
    render/scenegraph.cpp
    render/shaders.h
    testing/annotate.h
    testing/annotate.cpp
    testing/appdriver.h
    testing/appdriver.cpp
    testing/drivecommand.h
    testing/drivecommand.cpp
    testing/driverunner.h
    testing/driverunner.cpp
    testing/drivesession.h
    testing/drivesession.cpp
    testing/imagecompare.h
    testing/imagecompare.cpp
    testing/layoutcheck.h
    testing/layoutcheck.cpp
    testing/mcpserver.h
    testing/mcpserver.cpp
    testing/recorder.h
    testing/recorder.cpp
    testing/selector.h
    testing/selector.cpp
    testing/treechanges.h
    testing/treechanges.cpp
    testing/testrunner.h
    testing/testrunner.cpp
    testing/testsession.h
    testing/testsession.cpp
    text/embeddedfonts.h
    text/font.h
    text/font.cpp
    text/fontcollection.h
    text/fontcollection.cpp
    text/fontimpl.h
    text/linebreak.h
    text/linebreak.cpp
    text/textdocument.h
    text/syntax.h
    text/syntax.cpp
    text/textdocument.cpp
    text/textlayout.h
    text/textlayout.cpp
    text/textmask.h
    text/textmask.cpp
    text/textsegments.h
    text/textsegments.cpp
    window/appearance.h
    window/appearance.cpp
    window/application.h
    window/application.cpp
    window/systemclipboard.h
    window/systemclipboard.cpp
    window/dialogsink.h
    window/applicationdesktop.cpp
    window/commandline.h
    window/commandline.cpp
    window/commands.h
    window/datafolder.h
    window/datafolder.cpp
    window/desktop.h
    window/desktop.cpp
    window/dialogs.h
    window/dialogs.cpp
    window/eventqueue.h
    window/events.h
    window/frame.h
    window/frame.cpp
    window/log.h
    window/log.cpp
    window/options.h
    window/profile.h
    window/sdlinput.h
    window/sdlinput.cpp
    window/vmthread.h
    window/vmthread.cpp
    window/vmthreadhost.h
    window/vmthreadwindows.cpp
    window/vmthreaddesktop.cpp
    window/window.h
    window/window.cpp
)
# U30: the headers are installed as they are (include/ikizama/gui, cmake/Install.cmake), with the public one, ikizama/gui.h.
target_include_directories(gui PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_LIST_DIR}/../include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/ikizama/gui>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_link_libraries(gui PUBLIC
    ikizama::embed
    SDL3::SDL3
)
# U03: the JSON of the reflection of the shaders; U04: ICU (graphemes, bidi, line breaks) comes with it.
target_link_libraries(gui PRIVATE ikizama::common)
# U11: the debug adapter of the applications (module/debugrunner.h) and the exit codes of the tools.
target_link_libraries(gui PUBLIC ikizama::dap ikizama::driver)
# U12: the reports of the tests of the applications (testing/testrunner.h), those of `ikizama-dev test`.
target_link_libraries(gui PUBLIC ikizama::testing)
# The protocol of `ikizama-gui mcp`.
target_link_libraries(gui PUBLIC ikizama::mcp)
# U15: the setting of reduced motion of macOS (platform/motion.cpp) is read from AppKit.
if(APPLE)
    target_link_libraries(gui PRIVATE "-framework AppKit")
endif()
# U28: AccessKit, only in platform/accessibility.cpp (the screen readers); without it the tree is built, not shown to them.
if (IKIZAMA_GUI_ACCESSKIT_ENABLED)
    target_link_libraries(gui PRIVATE ikizama::accesskit)
    target_compile_definitions(gui PRIVATE IKIZAMA_GUI_ACCESSKIT=1)
endif()
# U27: the toasts of WinRT (platform/desktopwindows.cpp, C++/WinRT of the Windows SDK).
if(WIN32)
    target_link_libraries(gui PRIVATE windowsapp)
endif()

# U03: the compiled shaders, embedded; with IKIZAMA_GUI_SHADER_TOOLS the target ikizama-gui-shaders compiles them.
include(${CMAKE_CURRENT_LIST_DIR}/../cmake/Shaders.cmake)
ikizama_gui_embed_shaders(gui ${CMAKE_CURRENT_LIST_DIR}/../shaders)
if (IKIZAMA_GUI_SHADER_TOOLS)
    ikizama_gui_add_shader_compiler(${CMAKE_CURRENT_LIST_DIR}/../shaders)
endif()
# U04: the fonts embedded in the library (Inter), from gui/assets/fonts.
set(IKIZAMA_GUI_EMBEDDED_FONTS
    ${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/InterVariable.ttf
    ${CMAKE_CURRENT_LIST_DIR}/../assets/fonts/InterVariable-Italic.ttf
)
string(REPLACE ";" "," _FONTS_ARGUMENT "${IKIZAMA_GUI_EMBEDDED_FONTS}")
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.cpp
    COMMAND ${CMAKE_COMMAND} -DFILES=${_FONTS_ARGUMENT} -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.cpp
        -P ${CMAKE_CURRENT_LIST_DIR}/../cmake/embed-fonts.cmake
    DEPENDS ${IKIZAMA_GUI_EMBEDDED_FONTS} ${CMAKE_CURRENT_LIST_DIR}/../cmake/embed-fonts.cmake
    COMMENT "Embedding the fonts of the GUI"
    VERBATIM)
target_sources(gui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.cpp)
# U05: the built-in icons (Lucide), from gui/assets/icons.
file(GLOB IKIZAMA_GUI_EMBEDDED_ICONS CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/../assets/icons/*.svg)
string(REPLACE ";" "," _ICONS_ARGUMENT "${IKIZAMA_GUI_EMBEDDED_ICONS}")
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/icons.cpp
    COMMAND ${CMAKE_COMMAND} -DFILES=${_ICONS_ARGUMENT} -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/generated/icons.cpp
        -P ${CMAKE_CURRENT_LIST_DIR}/../cmake/embed-icons.cmake
    DEPENDS ${IKIZAMA_GUI_EMBEDDED_ICONS} ${CMAKE_CURRENT_LIST_DIR}/../cmake/embed-icons.cmake
    COMMENT "Embedding the icons of the GUI"
    VERBATIM)
target_sources(gui PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated/icons.cpp)
# The text (U04), the images and the SVG (U05) stay private to the files that use them.
target_link_libraries(gui PRIVATE
    SDL3_image::SDL3_image
    Freetype::Freetype
    harfbuzz::harfbuzz
    lunasvg::lunasvg
    plutovg::plutovg
)
