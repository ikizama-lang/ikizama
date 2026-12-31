#pragma once

// The C++ API of the GUI of Ikizama (U30, gui/docs/embedding.md): an application in C++ whose interface is written in
// Ikizama, `.iki` and `.ikui` files with the module ui and the controls, over the embedding API of the language
// (ikizama/embed.h). With the CMake package:
//
//     find_package(ikizama CONFIG REQUIRED COMPONENTS gui)
//     target_link_libraries(app PRIVATE ikizama::gui)
//
// What is here:
// - App (embedding/app.h): the application, with its native modules (Natives: the standard library, ui and those of the
//   application), the program it runs, the main loop of SDL (run(), or the application's own main callbacks), post() to
//   reach the VM thread from C++, the hot reload.
// - ItemType<T> (embedding/itemtype.h): a class of items written in C++ (T derives from Item and draws its content in
//   paint() on a RenderList: boxes, shadows, text, images, paths, layers), with properties that the scripts bind,
//   handlers of its signals and a constructor with named arguments, usable in the trees of the components.
// - HostModel (embedding/hostmodel.h): a model of the application for the views of the scripts (ui::Model<T>).
// - GpuItem, GpuPainter, GpuSurface (items/gpuitem.h, render/gpusurface.h): an item drawn by the application with its
//   own SDL_GPU pipeline.
//
// The types of the library are those of its implementation (namespace ikizama::gui), installed with it: until the 1.0
// of the GUI they may change from one version to the next.
#include "embedding/app.h"
#include "embedding/hostmodel.h"
#include "embedding/itemtype.h"
#include "items/gpuitem.h"
#include "items/item.h"
#include "items/rectangle.h"
#include "items/signal.h"
#include "items/text.h"
#include "module/natives.h"
#include "module/uimodule.h"
#include "reactive/observable.h"
#include "render/color.h"
#include "render/geometry.h"
#include "render/gpusurface.h"
#include "render/image.h"
#include "render/imagecontent.h"
#include "render/imagefile.h"
#include "render/renderlist.h"
#include "text/textlayout.h"
#include "window/application.h"
#include "window/options.h"
#include "window/vmthread.h"

#include <ikizama/embed.h>
