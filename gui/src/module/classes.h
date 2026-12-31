#pragma once

// U10: the classes and enums of the module ui, shared by its files (internal).
#include "items/input.h"
#include "items/mimedata.h"
#include "items/rectangle.h"
#include "module/components.h"
#include "module/support.h"
#include "module/uimodule.h"
#include "render/color.h"
#include "render/geometry.h"

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace ikizama::gui {

namespace module {

class ItemClass;

// U14: a property of an item class as the scripts see it: the field of the class and the member of its view
// (`item.properties.width`, a ui::Property). Its key in the graph (nullptr: not observed, a constant or a view whose own
// properties are), how it is read and written (no set: read-only).
struct ScriptProperty
{
    std::string name;
    // The class that declares it (`ui::Text`), for the messages.
    std::string className;
    Type type;
    const PropertyKey* key = nullptr;
    std::function<Constant(NativeContext&, Item&)> get;
    std::function<void(NativeContext&, Item&, const Constant&)> set;
};

// U18: a property of a view of an item (`item.anchors.margins`), which a component can bind: its key in the graph (of the
// item, `anchors.margins`), the item of a view and the view of an item.
struct ViewProperty
{
    std::string name;
    PropertyKey key;
    const NativeClass* klass = nullptr;
    // The function of the host that writes it, given the view and the value.
    NativeImplementation set;
    std::function<Item&(const Constant&)> itemOf;
    std::function<Constant(NativeContext&, Item&)> makeView;
};

// U15: an object of the module that is not an item but whose properties the reactive graph knows (an animation): bound in
// the trees of the components, its changes followed, its reactions kept by it. Its instances hold a
// std::shared_ptr<ScriptObject> (scriptObjectOf()).
struct ScriptObject
    : Observable
    , std::enable_shared_from_this<ScriptObject>
{
    Reactions reactions;
};

// U15: a property of such an object: how it is read and written (without the graph: the class's accessors do that).
struct ObjectProperty
{
    std::string name;
    std::string className;
    const PropertyKey* key = nullptr;
    std::function<Constant(NativeContext&, ScriptObject&)> get;
    std::function<void(NativeContext&, ScriptObject&, const Constant&)> set;
};

} // namespace module

struct UiModule::Classes
{
    // Values.
    module::NativeClass* color = nullptr;
    module::NativeClass* point = nullptr;
    module::NativeClass* size = nullptr;
    module::NativeClass* rect = nullptr;
    module::NativeClass* font = nullptr;
    module::NativeClass* shadow = nullptr;
    // Items.
    module::NativeClass* item = nullptr;
    module::NativeClass* rectangle = nullptr;
    module::NativeClass* text = nullptr;
    module::NativeClass* row = nullptr;
    module::NativeClass* column = nullptr;
    module::NativeClass* flow = nullptr;
    module::NativeClass* rowLayout = nullptr;
    module::NativeClass* columnLayout = nullptr;
    module::NativeClass* gridLayout = nullptr;
    module::NativeClass* stackLayout = nullptr;
    module::NativeClass* mouseArea = nullptr;
    module::NativeClass* flickable = nullptr;
    module::NativeClass* scrollBar = nullptr;
    module::NativeClass* textEdit = nullptr;
    // U05.
    module::NativeClass* image = nullptr;
    module::NativeClass* icon = nullptr;
    module::NativeClass* path = nullptr;
    module::NativeClass* layer = nullptr;
    // The views of the grouped properties of an item: `item.anchors.left`, `item.layout.fillWidth`, `area.drag.target`.
    module::NativeClass* anchorLine = nullptr;
    module::NativeClass* anchors = nullptr;
    module::NativeClass* layoutProperties = nullptr;
    module::NativeClass* drag = nullptr;
    // Events.
    module::NativeClass* pointerEvent = nullptr;
    module::NativeClass* wheelEvent = nullptr;
    module::NativeClass* pinchEvent = nullptr;
    module::NativeClass* keyEvent = nullptr;
    module::NativeClass* key = nullptr;
    // The application.
    module::NativeClass* appearance = nullptr;
    module::NativeClass* window = nullptr;
    module::NativeClass* timer = nullptr;
    // U14: the reactive classes.
    module::NativeClass* property = nullptr;
    module::NativeClass* signal = nullptr;
    module::NativeClass* connection = nullptr;
    // U15: the motions and the animations.
    module::NativeClass* motion = nullptr;
    module::NativeClass* ease = nullptr;
    module::NativeClass* spring = nullptr;
    module::NativeClass* animation = nullptr;
    module::NativeClass* propertyAnimation = nullptr;
    module::NativeClass* numberAnimation = nullptr;
    module::NativeClass* colorAnimation = nullptr;
    module::NativeClass* springAnimation = nullptr;
    module::NativeClass* pauseAnimation = nullptr;
    module::NativeClass* sequentialAnimation = nullptr;
    module::NativeClass* parallelAnimation = nullptr;
    // U23: the models and the views.
    module::NativeClass* model = nullptr;
    module::NativeClass* listModel = nullptr;
    module::NativeClass* filteredModel = nullptr;
    module::NativeClass* sortedModel = nullptr;
    module::NativeClass* treeModel = nullptr;
    module::NativeClass* itemView = nullptr;
    module::NativeClass* listView = nullptr;
    module::NativeClass* gridView = nullptr;
    module::NativeClass* tableView = nullptr;
    module::NativeClass* treeView = nullptr;
    module::NativeClass* tableColumn = nullptr;
    // U24: the popups, the dialogs of the system, the event of a window that closes.
    module::NativeClass* popup = nullptr;
    module::NativeClass* overlay = nullptr;
    module::NativeClass* fileDialog = nullptr;
    module::NativeClass* messageDialog = nullptr;
    // U27.
    module::NativeClass* trayIcon = nullptr;
    module::NativeClass* notification = nullptr;
    const module::NativeEnum* progressState = nullptr;
    module::NativeClass* closeEvent = nullptr;
    // U26: data, the clipboards, drag and drop.
    module::NativeClass* mimeData = nullptr;
    // U29: the styles of a text being edited.
    module::NativeClass* spanStyle = nullptr;
    module::NativeClass* syntax = nullptr;
    const module::NativeEnum* syntaxKind = nullptr;
    module::NativeClass* clipboard = nullptr;
    const module::NativeEnum* dropAction = nullptr;
    module::NativeClass* dragEvent = nullptr;
    module::NativeClass* dropArea = nullptr;
    module::NativeClass* dragObject = nullptr;
    // How the class of the Flickable is declared, the base of the views (module/itemclass.h).
    std::shared_ptr<const module::ItemClass> flickableClass;
    // U30: the bases of the items of an application in C++ (ikizama/gui.h, ItemType).
    std::shared_ptr<const module::ItemClass> itemClass;
    std::shared_ptr<const module::ItemClass> rectangleClass;
    // U25: the bases of the items of the menus.
    std::shared_ptr<const module::ItemClass> mouseAreaClass;
    std::shared_ptr<const module::ItemClass> popupClass;
    // U16.
    module::NativeClass* stateChange = nullptr;
    module::NativeClass* state = nullptr;
    module::NativeClass* transitionMotion = nullptr;
    module::NativeClass* transition = nullptr;
    // U15: the properties of the objects that are not items (stable), by class and name.
    std::map<std::pair<const module::NativeClass*, std::string>, std::unique_ptr<module::ObjectProperty>>
        objectProperties;
    [[nodiscard]] const module::ObjectProperty* findObjectProperty(const module::NativeClass& klass,
                                                                   const std::string& name) const
    {
        for (const auto* owner = &klass; owner != nullptr; owner = owner->baseClass()) {
            if (const auto found = objectProperties.find({owner, name}); found != objectProperties.end()) {
                return found->second.get();
            }
        }

        return nullptr;
    }
    // The properties of the item classes (stable: the functions of the classes point to them).
    std::deque<module::ScriptProperty> properties;
    // U18: the same by class and name (a class has those of its bases), and the ones of the views.
    std::map<std::pair<const module::NativeClass*, std::string>, const module::ScriptProperty*> propertiesByName;
    std::map<std::pair<const module::NativeClass*, std::string>, std::unique_ptr<module::ViewProperty>> viewProperties;
    [[nodiscard]] const module::ScriptProperty* findProperty(const module::NativeClass& klass,
                                                             const std::string& name) const
    {
        for (const auto* owner = &klass; owner != nullptr; owner = owner->baseClass()) {
            if (const auto found = propertiesByName.find({owner, name}); found != propertiesByName.end()) {
                return found->second;
            }
        }

        return nullptr;
    }
    [[nodiscard]] const module::ViewProperty* findViewProperty(const module::NativeClass& klass,
                                                               const std::string& name) const
    {
        const auto found = viewProperties.find({&klass, name});
        return found != viewProperties.end() ? found->second.get() : nullptr;
    }
    // Enums.
    const module::NativeEnum* alignment = nullptr;
    const module::NativeEnum* textAlign = nullptr;
    const module::NativeEnum* verticalAlign = nullptr;
    const module::NativeEnum* textWrap = nullptr;
    const module::NativeEnum* textElide = nullptr;
    // U25.
    const module::NativeEnum* mnemonic = nullptr;
    const module::NativeEnum* standardKey = nullptr;
    const module::NativeEnum* shortcutContext = nullptr;
    module::NativeClass* action = nullptr;
    module::NativeClass* contextMenuEvent = nullptr;
    module::NativeClass* menu = nullptr;
    module::NativeClass* menuItem = nullptr;
    module::NativeClass* menuBar = nullptr;
    const module::NativeEnum* textPurpose = nullptr;
    const module::NativeEnum* transformOrigin = nullptr;
    const module::NativeEnum* layoutDirection = nullptr;
    const module::NativeEnum* flowDirection = nullptr;
    const module::NativeEnum* cursor = nullptr;
    const module::NativeEnum* focusPolicy = nullptr;
    // U28.
    const module::NativeEnum* accessibleRole = nullptr;
    const module::NativeEnum* flickDirection = nullptr;
    const module::NativeEnum* boundsBehavior = nullptr;
    const module::NativeEnum* dragAxis = nullptr;
    const module::NativeEnum* mouseButton = nullptr;
    const module::NativeEnum* orientation = nullptr;
    const module::NativeEnum* colorScheme = nullptr;
    const module::NativeEnum* density = nullptr;
    // U05.
    const module::NativeEnum* fillMode = nullptr;
    const module::NativeEnum* imageStatus = nullptr;
    const module::NativeEnum* fillRule = nullptr;
    const module::NativeEnum* joinStyle = nullptr;
    const module::NativeEnum* capStyle = nullptr;
    // U23.
    const module::NativeEnum* selectionMode = nullptr;
    const module::NativeEnum* rowPosition = nullptr;
    // U24.
    const module::NativeEnum* popupSide = nullptr;
    const module::NativeEnum* popupPlace = nullptr;
    const module::NativeEnum* fileDialogMode = nullptr;
    const module::NativeEnum* messageLevel = nullptr;
    // The class of the instances of each item type (Item::typeName()).
    std::unordered_map<std::string_view, const module::NativeClass*> itemClasses;
    // U30: the type names of the items of an application in C++, the keys of itemClasses.
    std::deque<std::string> hostItemNames;
};

namespace module {

// The data of the values: immutable, shared by the copies.
struct ColorValue
{
    Color color;
};
struct PointValue
{
    Point point;
};
struct SizeValue
{
    Size size;
};
struct RectValue
{
    Rect rect;
};
struct FontValue
{
    std::string family;
    float size = 14;
    std::int64_t weight = 400;
    bool italic = false;
};
struct ShadowValue
{
    BoxShadow shadow;
};

// The events given to the handlers.
struct PointerEventValue
{
    PointerEvent event;
};
struct WheelEventValue
{
    WheelEvent event;
};
struct PinchEventValue
{
    PinchEvent event;
};
struct KeyEventValue
{
    KeyEvent event;
    // Taken by the handler (it calls `ignore()` to let it go to the parent).
    bool accepted = true;
};

// U25.
struct ContextMenuEventValue
{
    ContextMenuEvent event;
    bool accepted = true;
};

// U14: the data of a ui::Property: a value of its own (made by the script), or a property of an item (`item.properties.x`).
struct PropertyData final
    : Observable
    , std::enable_shared_from_this<PropertyData>
{
    // The key of the value of its own.
    static constexpr PropertyKey valueKey{"value"};

    std::string observableName() const override
    {
        return name.empty() ? std::string("property") : name;
    }

    // Its own: the value, its name in the messages, its bindings and handlers.
    core::common::TracedValue value;
    std::string name;
    Reactions reactions;
    // Of an item: the instance of the item (alive while the property is) and the property.
    core::common::TracedValue instance;
    const ScriptProperty* property = nullptr;
    // U31: a value of its own written by the program while the events run (a handler, the input: what the user did),
    // which a rebuild by the hot reload carries to the new program (UiModule::recordingWrites()).
    bool written = false;
};

void addEnums(NativeModule& ui, UiModule::Classes& classes);
// U24: ui::FileDialog, ui::MessageDialog (module/dialogs.cpp).
void addDialogs(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U27: ui::TrayIcon, ui::Notification, ui::setBadge() (module/desktop.cpp), after the menus; a menu added to a tray icon in
// a tree (`$add`): false when the parent is not a tray icon.
void addDesktop(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
bool addTrayMenu(UiModule& module, NativeContext& context, const Constant& parent, const Constant& child);
// U25: ui::Action and its enums (module/actions.cpp); the action of a value of ui::Action (nullptr for another value).
void addActions(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
[[nodiscard]] std::shared_ptr<Action> actionOf(const UiModule::Classes& classes, const Constant& value);
// The items of the menus (module/menus.cpp), after the popups.
void addMenus(NativeModule& ui, UiModule& module, UiModule::Classes& classes, const ItemClass& item);
// U26: ui::MimeData and ui::Clipboard (module/data.cpp); a value of ui::MimeData.
void addData(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
[[nodiscard]] Constant makeMimeData(NativeContext& context, const UiModule::Classes& classes, MimeData data);
[[nodiscard]] const MimeData& mimeDataOf(const Constant& value);
// U26: ui::DropAction, ui::DragEvent, ui::DropArea (module/dragdrop.cpp), after the items.
void addDropArea(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U26: ui::Drag, after ui::DropArea; the drag of a value of ui::Drag (nullptr for another value).
void addDrag(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U26: the arguments of a handler of a drag event (a ui::DragEvent).
[[nodiscard]] std::vector<embed::Value> dragEventArguments(UiModule& module, const DragEvent& event);
[[nodiscard]] std::shared_ptr<Drag> dragOf(const UiModule::Classes& classes, const Constant& value);
// U14: ui::Property<T>, ui::Signal<T>, ui::Connection (module/reactive.cpp), before the items.
void addReactive(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U14: a read of the property, for the graph (a binding that runs depends on it), when the value is read elsewhere.
inline void track(UiModule& module, const Observable& owner, const PropertyKey& key)
{
    (void)module.graph().read(owner, key, [] { return 0; });
}
// U14: reads a property of an item through the graph (a binding that reads it depends on it).
[[nodiscard]] Constant readProperty(UiModule& module,
                                    NativeContext& context,
                                    Item& item,
                                    const ScriptProperty& property);
// U14: a ui::Property of a property of an item.
[[nodiscard]] Constant makeItemProperty(NativeContext& context,
                                        const UiModule::Classes& classes,
                                        const Constant& instance,
                                        const ScriptProperty& property);
// U14: the class of `item.properties` of an item class (`ui::TextProperties`), its instance for an item, and the item.
NativeClass& addPropertiesView(NativeModule& ui,
                               const std::string& name,
                               const NativeClass* base,
                               const std::string& itemName);
[[nodiscard]] Constant makePropertiesView(NativeContext& context, const NativeClass& view, const Constant& instance);
[[nodiscard]] Constant viewInstanceOf(const Constant& view);
void addValues(NativeModule& ui, UiModule::Classes& classes);
// U20: `ui::appearance()` (module/appearance.cpp), after the values; the property of one in the graph (nullptr: not one).
void addAppearance(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
[[nodiscard]] std::pair<const Observable*, const PropertyKey*> appearanceKey(const Constant& value,
                                                                             const std::string& name);
void addItems(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U18: the hidden functions of the components (module/components.cpp), after the items and the windows.
void addComponents(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U18: the properties as targets of a binding: a ui::Property, a property of an item, of a view of an item, of a window
// (module/uimodule.cpp; nothing for a name that is not one of its properties that can be bound).
[[nodiscard]] BindingTarget propertyTarget(UiModule& module, PropertyData& data);
[[nodiscard]] BindingTarget itemTarget(UiModule& module, Item& item, const ScriptProperty& property);
[[nodiscard]] BindingTarget viewTarget(UiModule& module,
                                       NativeContext& context,
                                       const Constant& view,
                                       const ViewProperty& property);
[[nodiscard]] std::optional<BindingTarget> windowTarget(UiModule& module,
                                                        const Constant& window,
                                                        const std::string& name);
// U18: the property of a window in the graph (nullptr: not one), the item that fills it (nullptr: not a window).
[[nodiscard]] std::pair<const Observable*, const PropertyKey*> windowKey(const Constant& window,
                                                                         const std::string& name);
[[nodiscard]] std::shared_ptr<Item> windowRoot(const Constant& window);
[[nodiscard]] std::pair<std::shared_ptr<void>, Reactions*> windowReactions(const Constant& window);
// U18: calls the handler when the property of the object changes (an empty name: a ui::Property); how to remove it.
Delegate::MadeHandler connectChanges(
    UiModule& module, NativeContext& context, const Constant& object, const std::string& name, const Constant& handler);
// Two values that a write or a repeater takes as the same: the same number, text or object.
[[nodiscard]] bool sameValue(const Constant& a, const Constant& b);
// U12: `ui::test` (module/testing.cpp).
void addTesting(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U15: the motions, the animations and the behaviors (module/animations.cpp), after the items.
void addAnimations(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U16: the states, the transitions and the hidden functions of the components (module/states.cpp), after the animations.
void addStates(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U15: the object of an instance of a class whose data is a ScriptObject (an animation), nullptr for another value.
[[nodiscard]] ScriptObject* scriptObjectOf(const UiModule::Classes& classes, const Constant& value);
// U15: a write of the program or of a binding to a property with a behavior: animated (true) or to be written (false).
[[nodiscard]] bool behaviorWrite(UiModule& module,
                                 const Reactions& reactions,
                                 const PropertyKey& key,
                                 const Constant& value);
// U16: from now to the end of the frame the writes of the property are animated with the motion (a ui::Motion), from where
// it is (also another transition of it, or its behavior), and so are those that come while it moves (a binding whose
// value changes): the transition between two states. U0005 when the property cannot be animated.
void beginTransition(
    UiModule& module, NativeContext& context, const Constant& object, const std::string& name, const Constant& motion);
// U16: the property stops where it is, no longer in a transition.
void endTransition(Reactions& reactions, const PropertyKey& key);
// U16: the function runs when the animation that moves the property reaches its end (not when another write takes its
// place); false: nothing animates it.
bool finishAnimation(const Reactions& reactions, const PropertyKey& key, std::function<void()> finish);
// U16: where the animation of a behavior or of a transition brings the property, and what runs then; nullopt: none does.
struct AnimatedEnd
{
    Constant value;
    std::function<void()> finish;
};
[[nodiscard]] std::optional<AnimatedEnd> animatedEnd(UiModule& module,
                                                     NativeContext& context,
                                                     const Reactions& reactions,
                                                     const PropertyKey& key);
// U15: the part of the node of an item that a property is (its opacity, x, y, scale, rotation), nullopt for another one.
[[nodiscard]] std::optional<NodeChannel> channelOf(const PropertyKey& key);
// U23: the models of the lists (module/models.cpp), after the reactive classes; the views (module/views.cpp), after the
// animations.
void addModels(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
void addTreeModel(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
void addItemViews(NativeModule& ui, UiModule& module, UiModule::Classes& classes);
// U15: a part added to a group of animations in a tree (`$add`); false: the group is not one.
bool addAnimationPart(UiModule& module, NativeContext& context, const Constant& group, const Constant& part);
// U23: a column added to a table in a tree (`$add`); false: the parent is not a table, or the child not a column.
bool addTableColumn(UiModule& module, const Constant& parent, const Constant& child);
// U15: an animation of a tree, kept by the item around it (the module does not hold it while it runs).
void ownAnimation(UiModule& module, const Constant& animation, Item& owner);
// U15: the target of a binding on a property of an object that is not an item.
[[nodiscard]] BindingTarget objectTarget(UiModule& module, ScriptObject& object, const ObjectProperty& property);

[[nodiscard]] Constant makeColor(NativeContext& context, const UiModule::Classes& classes, const Color& color);
[[nodiscard]] const Color& colorOf(const Constant& value);
[[nodiscard]] Constant makePoint(NativeContext& context, const UiModule::Classes& classes, Point point);
[[nodiscard]] Constant makeRect(NativeContext& context, const UiModule::Classes& classes, const Rect& rect);
// `#rrggbb`, `#rrggbbaa` when not opaque.
[[nodiscard]] std::string colorText(const Color& color);

} // namespace module
} // namespace ikizama::gui
